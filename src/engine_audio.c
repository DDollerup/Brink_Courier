#include "engine_audio.h"
#include "soundtrack.h"

#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { BLOCK=512, CHANNELS=2, RATE=44100, SAMPLES=BLOCK*CHANNELS };
enum { IDLE, ONSET, THRUST, SURGE, CRUISE_LOOP, STEM_COUNT, BOOST=256, ENABLED=512, CRUISING=1024 };
enum { CRUISE_FADE_BLOCKS=22 };
typedef struct {
    uint32_t blocks;
    float *pcm;
} Stem;

static struct {
    Stem stems[STEM_COUNT];
    SDL_AudioDeviceID output;
    SDL_atomic_t command;
    int last_enabled_command;
    unsigned idle,thrust,boost,attack,cruise,cruise_fade;
    float load,boost_weight;
    bool was_boost;
} engine;

static void mix_engine(void *unused,Uint8 *stream,int length) {
    (void)unused;
    int command=SDL_AtomicGet(&engine.command);
    if (length!=(int)(SAMPLES*sizeof(int16_t))) {
        SDL_memset(stream,0,(size_t)length);
        return;
    }
    bool fading_out=!(command&ENABLED);
    if (fading_out) {
        command=engine.last_enabled_command;
        if (!command) {
            SDL_memset(stream,0,(size_t)length);
            return;
        }
    }
    engine.last_enabled_command=fading_out ? 0 : command;
    bool cruising=(command&CRUISING)!=0;
    bool active=!cruising && (command&BOOST)!=0;
    // Crossfade over 255 ms. A change of guidance or throttle never
    // restarts the loop, and a cancelled transition reverses in place.
    unsigned from=engine.cruise_fade;
    if (cruising && from<CRUISE_FADE_BLOCKS) engine.cruise_fade++;
    if (!cruising && from) engine.cruise_fade--;
    Stem cruise=engine.stems[CRUISE_LOOP];
    const float *cruise_pcm=cruise.pcm+engine.cruise*SAMPLES;
    engine.cruise=(engine.cruise+1)%cruise.blocks;
    // The cruise stem has thrust's RMS. Match the former half-throttle mix.
    const float cruise_level=.256f;
    float a=(float)from/CRUISE_FADE_BLOCKS,b=(float)engine.cruise_fade/CRUISE_FADE_BLOCKS;
    // These phase-locked stems are correlated. Equal-power fades swell here.
    float normal_gain=1-a,cruise_gain=cruise_level*a;
    float normal_step=(a-b)/BLOCK;
    float cruise_step=cruise_level*(b-a)/BLOCK;
    float target=(command&127)/100.f;
    // A quick re-press continues the audible tail instead of jumping to frame zero.
    if (active && !engine.was_boost && engine.boost_weight<.005f) engine.attack=0;
    engine.was_boost=active;
    float wanted=active ? 1.f : 0.f;
    float load_change=(target-engine.load)/BLOCK*.12f;
    float boost_change=(wanted-engine.boost_weight)/BLOCK*.16f;
    Stem idle=engine.stems[IDLE],thrust=engine.stems[THRUST];
    Stem surge=engine.stems[SURGE],onset=engine.stems[ONSET];
    const float *idle_pcm=idle.pcm+engine.idle*SAMPLES;
    const float *thrust_pcm=thrust.pcm+engine.thrust*SAMPLES;
    const float *boost_pcm=surge.pcm+engine.boost*SAMPLES;
    // Let the onset play through release. Blend its last ~93 ms into the
    // running surge with equal-power gains interpolated between blocks.
    const float *attack_pcm=NULL;
    float attack_gain=0, surge_gain=1, attack_step=0, surge_step=0;
    if ((active || engine.boost_weight>0.f) && engine.attack<onset.blocks) {
        unsigned left=onset.blocks-engine.attack;
        unsigned overlap=onset.blocks<8 ? onset.blocks : 8;
        const float *start=onset.pcm+engine.attack++*SAMPLES;
        if (left>overlap) boost_pcm=start;
        else {
            attack_pcm=start;
            float a=(float)left/overlap, b=(float)(left-1)/overlap;
            attack_gain=sqrtf(a);
            surge_gain=sqrtf(1.f-a);
            attack_step=(sqrtf(b)-attack_gain)/BLOCK;
            surge_step=(sqrtf(1.f-b)-surge_gain)/BLOCK;
        }
    }
    engine.idle=(engine.idle+1)%idle.blocks;
    engine.thrust=(engine.thrust+1)%thrust.blocks;
    engine.boost=(engine.boost+1)%surge.blocks;

    int16_t *out=(int16_t *)stream;
    for (unsigned i=0;i<SAMPLES;i+=CHANNELS) {
        engine.load+=load_change;
        engine.boost_weight+=boost_change;
        float idle_gain=.36f*(1.f-engine.load)*(1.f-engine.boost_weight);
        float thrust_gain=.46f*engine.load*(1.f-engine.boost_weight);
        float boost_gain=.50f*engine.boost_weight;
        for (unsigned channel=0;channel<CHANNELS;channel++) {
            unsigned j=i+channel;
            float boosted=boost_pcm[j];
            if (attack_pcm) boosted=attack_pcm[j]*attack_gain+boosted*surge_gain;
            float sample=idle_pcm[j]*idle_gain+thrust_pcm[j]*thrust_gain+boosted*boost_gain;
            if (from || engine.cruise_fade)
                sample=sample*normal_gain+cruise_pcm[j]*cruise_gain;
            out[j]=(int16_t)(fminf(1.f,fmaxf(-1.f,sample))*32767.f);
        }
        attack_gain+=attack_step;
        surge_gain+=surge_step;
        normal_gain+=normal_step;
        cruise_gain+=cruise_step;
    }
    if (fading_out) {
        // Continue the flight mix for one block, tapering to zero before UI silence.
        for (unsigned frame=0;frame<BLOCK;frame++) {
            float gain=(float)(BLOCK-1-frame)/(BLOCK-1);
            unsigned i=frame*CHANNELS;
            out[i]=(int16_t)(out[i]*gain);
            out[i+1]=(int16_t)(out[i+1]*gain);
        }
        engine.was_boost=false;
        engine.boost_weight=0;
        engine.cruise_fade=0;
    }
}

static void SDLCALL render_audio(void *unused,Uint8 *stream,int length) {
    mix_engine(unused,stream,length);
    if (length==SAMPLES*sizeof(int16_t)) soundtrack_mix((int16_t *)stream);
}

bool engine_audio_open(const char *path) {
    FILE *file=fopen(path,"rb");
    if (!file) return false;
    bool loaded=true;
    for (unsigned i=0;i<STEM_COUNT && loaded;i++) {
        Stem *stem=&engine.stems[i];
        loaded=fread(&stem->blocks,sizeof(stem->blocks),1,file)==1 &&
               stem->blocks>0 && stem->blocks<4096;
        if (loaded) {
            unsigned count=stem->blocks*SAMPLES;
            stem->pcm=malloc(count*sizeof(*stem->pcm));
            loaded=stem->pcm && fread(stem->pcm,sizeof(*stem->pcm),count,file)==count;
        }
    }
    fclose(file);
    if (loaded && SDL_InitSubSystem(SDL_INIT_AUDIO)==0) {
        SDL_AudioSpec desired={.freq=RATE,.format=AUDIO_S16SYS,.channels=CHANNELS,
                               .samples=BLOCK,.callback=render_audio};
        engine.output=SDL_OpenAudioDevice(NULL,0,&desired,NULL,0);
        if (engine.output) {
            SDL_PauseAudioDevice(engine.output,0);
            return true;
        }
    }
    engine_audio_close();
    return false;
}

void engine_audio_update(bool enabled,float throttle,bool boosting,bool cruising) {
    int percent=(int)(fminf(1.f,fmaxf(0.f,throttle))*100);
    SDL_AtomicSet(&engine.command,enabled ? ENABLED|percent|(boosting ? BOOST : 0)|
                  (cruising ? CRUISING : 0) : 0);
}

void engine_audio_close(void) {
    if (engine.output) SDL_CloseAudioDevice(engine.output);
    for (unsigned i=0;i<STEM_COUNT;i++) free(engine.stems[i].pcm);
    SDL_memset(&engine,0,sizeof(engine));
}
