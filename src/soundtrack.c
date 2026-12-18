#include "soundtrack.h"
#include <SDL.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

enum { RATE=44100, FRAMES=512, WIDTH=FRAMES*2, BUFFER=12, SPLIT=9,
       PLAYER_FIRST=2, ENEMY_FIRST=6, GENERAL_FIRST=9, CHANNELS=16 };
typedef struct { uint32_t offset,frames; } Entry;
typedef struct { FILE *file; unsigned remaining; Track id; } Stream;
typedef struct { int cue; unsigned pos,delay; float gain; } Voice;
static struct {
    Entry index[MUSIC_COUNT+CUE_COUNT];
    char path[2][1024];
    float duration[MUSIC_COUNT];
    int16_t *samples[CUE_COUNT];
    SDL_Thread *worker;
    SDL_atomic_t consumed,stop,request,ready,events,contact,duck,volume[LEVELS];
    SDL_atomic_t enemy_shots[2];
    unsigned duck_frames;
    float ring[BUFFER][WIDTH];
    unsigned read,write;
    Voice fx[CHANNELS];
    int queue[16],queued;
    float music_gain;
    Score score;
    Game previous;
    bool valid,warned;
} audio;

static void start(Stream *s,Track id) {
    if (s->file) fclose(s->file);
    *s=(Stream){.id=id};
    if (id==SILENT) return;
    s->file=fopen(audio.path[(int)id>=SPLIT],"rb");
    if (s->file && !fseek(s->file,audio.index[id].offset,SEEK_SET))
        s->remaining=audio.index[id].frames;
}

static void read_music(Stream *s,float *out,float gain,float end) {
    if (!s->remaining) return;
    int16_t pcm[WIDTH];
    unsigned frames=s->remaining<FRAMES ? s->remaining : FRAMES;
    if (fread(pcm,4,frames,s->file)!=frames) { s->remaining=0; return; }
    s->remaining-=frames;
    // -5 dB relative to the original combat score, before transient ducking.
    float level=MUSIC_GAIN*(s->id>=BREAKAWAY && s->id<=HARD_BURN ? .31f*.5623413f : .39f);
    float delta=(end-gain)/FRAMES;
    for (unsigned i=0;i<frames;i++,gain+=delta) {
        out[2*i]+=pcm[2*i]*level*gain;
        out[2*i+1]+=pcm[2*i+1]*level*gain;
    }
}

// One producer owns both file cursors. The SDL callback never performs disk I/O.
static int SDLCALL stream_music(void *unused) {
    (void)unused;
    Stream current={.id=SILENT},old={.id=SILENT};
    float fraction=1,step=0;
    while (!SDL_AtomicGet(&audio.stop)) {
        if (SDL_AtomicGet(&audio.ready)==BUFFER) { SDL_Delay(4); continue; }
        int request=SDL_AtomicGet(&audio.request);
        if (request && (fraction>=1 || (request>>8)<=600)) {
            request=SDL_AtomicSet(&audio.request,0);
            start(&old,SILENT);
            old=current;
            current=(Stream){0};
            start(&current,(Track)((request&255)-1));
            fraction=0;
            step=1000.f*FRAMES/(RATE*(request>>8));
        }
        float *block=audio.ring[audio.write];
        memset(block,0,sizeof(audio.ring[0]));
        float next=fminf(1,fraction+step);
        if (fraction<1) read_music(&old,block,cosf(fraction*1.57079633f),cosf(next*1.57079633f));
        read_music(&current,block,sinf(fraction*1.57079633f),sinf(next*1.57079633f));
        if (fraction<1 && next>=1) start(&old,SILENT);
        fraction=next;
        audio.write=(audio.write+1)%BUFFER;
        SDL_AtomicAdd(&audio.ready,1);
    }
    start(&old,SILENT);
    start(&current,SILENT);
    return 0;
}

static bool load_bank(int bank,int first,int count) {
    FILE *f=fopen(audio.path[bank],"rb");
    if (!f) return false;
    char tag[4];
    bool ok=fread(tag,1,4,f)==4 && !memcmp(tag,"BCM1",4) &&
            fread(audio.index+first,sizeof(Entry),count,f)==(size_t)count;
    for (int i=first;ok && i<first+count;i++) {
        Entry e=audio.index[i];
        ok=e.frames && e.frames<=(i<MUSIC_COUNT ? 120u : 10u)*RATE;
        if (!ok) break;
        if (i<MUSIC_COUNT) audio.duration[i]=(float)e.frames/RATE;
        else {
            int16_t *p=audio.samples[i-MUSIC_COUNT]=malloc(4*e.frames);
            ok=p && !fseek(f,e.offset,SEEK_SET) && fread(p,4,e.frames,f)==e.frames;
        }
    }
    fclose(f);
    return ok;
}

bool soundtrack_open(const char *folder) {
    snprintf(audio.path[0],sizeof(audio.path[0]),"%sscore.bin",folder);
    snprintf(audio.path[1],sizeof(audio.path[1]),"%sscore2.bin",folder);
    if (load_bank(0,0,SPLIT) && load_bank(1,SPLIT,MUSIC_COUNT+CUE_COUNT-SPLIT)) {
        // Horizon fades steeply after 75 s. Start the 1.5 s crossfade
        // there, before the quiet reverb tail of the 82 s master.
        audio.duration[HORIZON]-=5.5f;
        for (int i=0;i<LEVELS;i++) SDL_AtomicSet(&audio.volume[i],100);
        audio.worker=SDL_CreateThread(stream_music,"Score",NULL);
        if (audio.worker) return true;
    }
    soundtrack_close();
    return false;
}

void soundtrack_close(void) {
    SDL_AtomicSet(&audio.stop,1);
    if (audio.worker) SDL_WaitThread(audio.worker,NULL);
    for (int i=0;i<CUE_COUNT;i++) free(audio.samples[i]);
    memset(&audio,0,sizeof(audio));
}

void soundtrack_notify(SoundCue cue) {
    if (!audio.worker || (unsigned)cue>=CUE_COUNT) return;
    int pending;
    do { pending=SDL_AtomicGet(&audio.events); }
    while (!SDL_AtomicCAS(&audio.events,pending,pending|(1<<cue)));
}

// A successful volley resets the shooter’s cooldown. Keep the nearest
// simultaneous volley of each type so identical samples cannot pile up.
static void enemy_fire(const Game *old,const Game *g) {
    if (old->screen!=FLIGHT || g->screen!=FLIGHT) return;
    for (int i=0;i<ENEMY_COUNT;i++) {
        const Enemy *a=&old->enemies[i],*b=&g->enemies[i];
        if (!a->alive || !b->alive || !b->behavior || a->behavior!=b->behavior ||
            b->shot<=a->shot) continue;
        ItemId gun=b->behavior->gun;
        if (gun!=PULSE && gun!=NEEDLE) continue;
        float distance=length(sub(b->position,g->position));
        if (distance>=1200.f) continue;
        int gain=(int)(550.f*(1.f-distance/1200.f));
        SDL_atomic_t *pending=&audio.enemy_shots[gun==NEEDLE];
        int prev;
        do {
            prev=SDL_AtomicGet(pending);
            if (prev>=gain) break;
        } while (!SDL_AtomicCAS(pending,prev,gain));
    }
}

void soundtrack_update(const Game *g,bool title,bool overlay,const unsigned char levels[LEVELS],float dt) {
    if (!audio.worker) return;
    for (int i=0;i<LEVELS;i++) SDL_AtomicSet(&audio.volume[i],levels[i]);
    // Use delivered samples for phrase timing, game time for threat timers.
    float played=SDL_AtomicSet(&audio.consumed,0)*((float)FRAMES/RATE);
    bool paused=!title && (overlay || g->screen==PAUSE || g->cinematic.paused);
    bool change=paused ? score_pause_step(&audio.score,played,audio.duration) :
                         score_step(&audio.score,g,title,dt,played,audio.duration);
    if (change)
        SDL_AtomicSet(&audio.request,((int)(audio.score.fade*1000)<<8)|(audio.score.track+1));
    bool radio=!title && (g->radio.id!=RADIO_NONE || (g->notice_time>0 && g->notice_speaker!=SPEAKER_NONE) || (g->cinematic.id && cutscene_cue(&g->cinematic) &&
                cutscene_cue(&g->cinematic)->speaker!=SPEAKER_NONE));
    SDL_AtomicSet(&audio.duck,radio ? 42 : overlay ? 65 : 100);
    bool contact=false;
    if (!title && !overlay && g->screen==FLIGHT)
        for (int i=0;i<GUN_COUNT;i++) contact|=g->mining_beams[i].active && g->mining_beams[i].vein_contact;
    SDL_AtomicSet(&audio.contact,contact);
    if (audio.valid && !title) {
        if (!paused) enemy_fire(&audio.previous,g);
        unsigned events=sound_events(&audio.previous,g);
        if (g->shield>0 || g->screen==BERTH) audio.warned=false;
        if ((events&(1u<<HULL_HIT)) && g->shield<=0 && !audio.warned) {
            events|=1u<<DAMAGED;
            audio.warned=true;
        }
        if (events) {
            int pending;
            do { pending=SDL_AtomicGet(&audio.events); }
            while (!SDL_AtomicCAS(&audio.events,pending,pending|(int)events));
        }
    } else audio.warned=false;
    audio.valid=!title;
    if (!title) audio.previous=*g;
}

// Player and enemy shots have independent budgets. Prefer an empty
// voice, then replace the oldest tail when a pool is full.
static void play_effect(int cue,int first,int end,float gain) {
    int slot=first;
    for (int j=first;j<end;j++) {
        if (!audio.fx[j].cue) { slot=j; break; }
        if (audio.fx[j].pos>audio.fx[slot].pos) slot=j;
    }
    audio.fx[slot]=(Voice){.cue=cue+1,.delay=cue==GATE_IN ? RATE/5 : 0,.gain=gain};
}

static void trigger(int cue) {
    if (cue>=DEPLETED) {
        if (audio.queued<16) audio.queue[audio.queued++]=cue;
        return;
    }
    if (cue==PULSE_SOUND || cue==NEEDLE_SOUND) {
        play_effect(cue,PLAYER_FIRST,ENEMY_FIRST,1.f);
        if (audio.duck_frames<RATE/3) audio.duck_frames=RATE/3;
        return;
    }
    if (cue>=EXPLOSION && cue<=EXPLOSION_C) audio.duck_frames=RATE/2;
    play_effect(cue,GENERAL_FIRST,CHANNELS,1.f);
}

void soundtrack_mix(int16_t *out) {
    if (!audio.worker) return;
    unsigned events=SDL_AtomicSet(&audio.events,0);
    for (int i=0;i<CUE_COUNT;i++) if (events&(1u<<i)) trigger(i);
    for (int k=0;k<2;k++) {
        int gain=SDL_AtomicSet(&audio.enemy_shots[k],0);
        if (gain) play_effect(k ? NEEDLE_SOUND : PULSE_SOUND,ENEMY_FIRST,GENERAL_FIRST,gain*.001f);
    }
    if (!audio.fx[0].cue && audio.queued) {
        audio.fx[0]=(Voice){.cue=audio.queue[0]+1,.gain=1};
        audio.queued--;
        memmove(audio.queue,audio.queue+1,audio.queued*sizeof(int));
    }
    bool contact=SDL_AtomicGet(&audio.contact);
    if (contact && !audio.fx[1].cue) audio.fx[1]=(Voice){.cue=CONTACT_SOUND+1,.gain=1};
    float volume[LEVELS];
    for (int i=0;i<LEVELS;i++) volume[i]=SDL_AtomicGet(&audio.volume[i])*.01f;
    float target=volume[MUSIC]*(audio.fx[0].cue ? .29f : SDL_AtomicGet(&audio.duck)*.01f);
    if (audio.duck_frames) {
        if (volume[EFFECTS]>0) target=fminf(target,volume[MUSIC]*.78f);
        audio.duck_frames=audio.duck_frames>FRAMES ? audio.duck_frames-FRAMES : 0;
    }
    float gain=audio.music_gain;
    float delta=(target-gain)*(target<gain ? .23f : .035f)/FRAMES;
    float mix[WIDTH];
    bool ready=SDL_AtomicGet(&audio.ready)>0;
    for (int i=0;i<WIDTH;i++) {
        if (!(i&1)) gain+=delta;
        mix[i]=out[i]*volume[ENGINE]+(ready ? audio.ring[audio.read][i]*gain : 0);
    }
    audio.music_gain=gain;
    if (ready) {
        audio.read=(audio.read+1)%BUFFER;
        SDL_AtomicAdd(&audio.ready,-1);
        SDL_AtomicAdd(&audio.consumed,1);
    }
    // Mix speech last so only the voice gives way on unusually loud overlaps.
    for (int j=CHANNELS-1;j>=0;j--) {
        Voice *v=&audio.fx[j];
        if (!v->cue) continue;
        int cue=v->cue-1;
        unsigned length=2*audio.index[MUSIC_COUNT+cue].frames;
        float level=j==0 ? .98f*volume[VOICE] : .48f*volume[EFFECTS]*v->gain;
        if (j==0) {
            unsigned available=length-v->pos;
            for (unsigned i=0;i<WIDTH && i<available;i++) {
                float speech=audio.samples[cue][v->pos+i];
                float combined=mix[i]+speech*level;
                if (combined>32512.f && speech>0)
                    level=fmaxf(0,(32512.f-mix[i])/speech);
                else if (combined< -32512.f && speech<0)
                    level=fmaxf(0,(-32512.f-mix[i])/speech);
            }
        }
        for (unsigned i=0;i<WIDTH;i++) {
            if (v->delay) { if (i&1) v->delay--; continue; }
            float fade=j==1 && !contact ? 1.f-(float)i/WIDTH : 1;
            mix[i]+=audio.samples[cue][v->pos++]*level*fade;
            if (v->pos==length) {
                if (j==1 && contact) v->pos=0;
                else { v->cue=0; break; }
            }
        }
        if (j==1 && !contact) v->cue=0;
    }
    for (int i=0;i<WIDTH;i++) {
        float value=mix[i]*volume[MASTER];
        out[i]=(int16_t)fminf(32767,fmaxf(-32768,value));
    }
}
