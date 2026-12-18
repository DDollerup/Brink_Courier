#include "intro.h"
#include <stdio.h>
#include <stdlib.h>

#ifdef BRINK_VITA
#include <malloc.h>
#include <psp2/avplayer.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/processmgr.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#ifndef BRINK_FFMPEG
#define BRINK_FFMPEG "ffmpeg"
#endif
#endif

enum { W=960, H=544, RATE=44100, FRAME_BYTES=W*H*3/2 };
static struct {
    SDL_Texture *texture;
    SDL_AudioDeviceID output;
    float gain;
    bool paused,visible;
    Uint32 last_frame;
#ifdef BRINK_VITA
    bool initialized;
    SceAvPlayerHandle player;
#else
    FILE *video,*audio;
    pid_t vid_pid,aud_pid;
    unsigned frames;
    Uint32 start,pause_at;
    unsigned char *pixels;
#endif
} movie;

static void queue(const int16_t *samples,unsigned bytes) {
    if (!movie.output) return;
    int16_t scaled[4096];
    while (bytes>=2) {
        unsigned n=bytes>sizeof(scaled) ? sizeof(scaled) : bytes;
        for (unsigned i=0;i<n/2;i++) scaled[i]=(int16_t)(samples[i]*movie.gain);
        SDL_QueueAudio(movie.output,scaled,n);
        samples+=n/2;
        bytes-=n;
    }
}

#ifdef BRINK_VITA
static void *allocate(void *ctx,uint32_t alignment,uint32_t size) {
    (void)ctx;
    return memalign(alignment,size);
}
static void release(void *ctx,void *ptr) { (void)ctx; free(ptr); }
// Hardware decoding needs physically contiguous frame buffers.
static void *frame_alloc(void *ctx,uint32_t alignment,uint32_t size) {
    (void)ctx; (void)alignment;
    SceUID block=sceKernelAllocMemBlock("ComicFrame",SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,
                                        (size+0xfffffu)&~0xfffffu,NULL);
    if (block<0) return NULL;
    void *base=NULL;
    if (sceKernelGetMemBlockBase(block,&base)<0) sceKernelFreeMemBlock(block);
    return base;
}
static void frame_free(void *ctx,void *ptr) {
    (void)ctx;
    if (!ptr) return;
    SceUID block=sceKernelFindMemBlockByAddr(ptr,0);
    if (block>=0) sceKernelFreeMemBlock(block);
}
static bool decoder_open(char *path) {
    if (sceSysmoduleIsLoaded(SCE_SYSMODULE_AVPLAYER)!=0 && sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER)<0) return false;
    SceAvPlayerInitData init={
        .memoryReplacement={NULL,allocate,release,frame_alloc,frame_free},
        .basePriority=0xa0,.numOutputVideoFrameBuffers=3,.autoStart=1
    };
    movie.player=sceAvPlayerInit(&init);
    // AVPlayer returns a heap pointer in a signed handle on hardware.
    // A valid pointer can have its high bit set, just like an error code.
    movie.initialized=(uint32_t)movie.player>=0x81000000u && (uint32_t)movie.player<0xe0000000u;
    return movie.initialized && sceAvPlayerAddSource(movie.player,path)>=0;
}
static bool decode(Uint32 now) {
    (void)now;
    SceAvPlayerFrameInfo frame;
    // AVPlayer advances its video clock as we consume AAC blocks.
    // Keep only a short lead over the physical output.
    while ((!movie.output || SDL_GetQueuedAudioSize(movie.output)<8192) &&
           sceAvPlayerGetAudioData(movie.player,&frame)) {
        SceAvPlayerAudio a=frame.details.audio;
        if (a.sampleRate==RATE && a.channelCount==2) queue((int16_t *)frame.pData,a.size);
        if (!movie.output) break;
    }
    if (sceAvPlayerGetVideoData(movie.player,&frame)) {
        if (frame.details.video.width!=W || frame.details.video.height!=H ||
            SDL_UpdateNVTexture(movie.texture,NULL,frame.pData,W,frame.pData+W*H,W)<0) return false;
        movie.visible=true;
        movie.last_frame=SDL_GetTicks();
    }
    return !movie.visible || sceAvPlayerIsActive(movie.player);
}
#else
// The desktop runner decodes the same MP4. Pass the asset path as an
// argument, never through a shell, including for user-supplied art folders.
static FILE *decoder(char *path,bool video,pid_t *pid) {
    int fd[2];
    if (pipe(fd)<0) return NULL;
    // The audio child must not keep the video pipe open during skip.
    fcntl(fd[0],F_SETFD,FD_CLOEXEC);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions,fd[0]);
    posix_spawn_file_actions_adddup2(&actions,fd[1],STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions,fd[1]);
    char *args[]={BRINK_FFMPEG,"-nostdin","-v","error","-i",path,
                  video?"-an":"-vn","-f",video?"rawvideo":"s16le","pipe:1",NULL};
    int result=posix_spawnp(pid,args[0],&actions,NULL,args,environ);
    posix_spawn_file_actions_destroy(&actions);
    close(fd[1]);
    if (result) { close(fd[0]); *pid=0; return NULL; }
    FILE *stream=fdopen(fd[0],"rb");
    if (!stream) close(fd[0]);
    return stream;
}
static void stop(FILE *stream,pid_t pid) {
    if (pid>0) kill(pid,SIGKILL);
    if (stream) fclose(stream);
    if (pid>0) while (waitpid(pid,NULL,0)<0 && errno==EINTR) {}
}
static bool decoder_open(char *path) {
    movie.pixels=malloc(FRAME_BYTES);
    movie.video=decoder(path,true,&movie.vid_pid);
    movie.audio=decoder(path,false,&movie.aud_pid);
    return movie.pixels && movie.video && movie.audio;
}
static bool decode(Uint32 now) {
    if (movie.frames && (now-movie.start)*24<movie.frames*1000) return true;
    if (fread(movie.pixels,1,FRAME_BYTES,movie.video)!=FRAME_BYTES) return false;
    if (SDL_UpdateTexture(movie.texture,NULL,movie.pixels,W)<0) return false;
    // Alternate 1837 and 1838 stereo samples per 24 Hz frame.
    int16_t pcm[1838*2];
    unsigned count=(1837+movie.frames%2)*2;
    queue(pcm,2*fread(pcm,2,count,movie.audio));
    movie.last_frame=SDL_GetTicks();
    if (!movie.frames++) movie.start=movie.last_frame;
    movie.visible=true;
    return true;
}
#endif

void intro_close(void) {
#ifdef BRINK_VITA
    if (movie.initialized) {
        sceAvPlayerStop(movie.player);
        sceAvPlayerClose(movie.player);
    }
    // Keep AVPlayer resident until process exit. Its controller can still be exiting.
#else
    stop(movie.video,movie.vid_pid);
    stop(movie.audio,movie.aud_pid);
    free(movie.pixels);
#endif
    if (movie.output) SDL_CloseAudioDevice(movie.output);
    if (movie.texture) SDL_DestroyTexture(movie.texture);
    SDL_zero(movie);
}

bool intro_open(SDL_Renderer *renderer,const char *folder,float gain) {
    char path[1100];
    snprintf(path,sizeof(path),"%sintro.mp4",folder);
#ifdef BRINK_VITA
    Uint32 format=SDL_PIXELFORMAT_NV12;
#else
    Uint32 format=SDL_PIXELFORMAT_IYUV;
#endif
    movie.texture=SDL_CreateTexture(renderer,format,SDL_TEXTUREACCESS_STREAMING,W,H);
    if (!movie.texture || !decoder_open(path)) {
        intro_close();
        return false;
    }
    movie.gain=gain;
    SDL_AudioSpec spec={.freq=RATE,.format=AUDIO_S16SYS,.channels=2,.samples=512};
    movie.output=SDL_OpenAudioDevice(NULL,0,&spec,NULL,0);
    if (movie.output) SDL_PauseAudioDevice(movie.output,0);
    movie.last_frame=SDL_GetTicks();
    return true;
}

bool intro_paused(void) { return movie.paused; }

bool intro_draw(SDL_Renderer *renderer,bool toggle_pause,bool skip) {
    if (skip) return false;
    Uint32 now=SDL_GetTicks();
#ifdef BRINK_VITA
    sceKernelPowerTick(0);
#endif
    if (toggle_pause) {
        movie.paused=!movie.paused;
        if (movie.output) SDL_PauseAudioDevice(movie.output,movie.paused);
#ifdef BRINK_VITA
        if (movie.paused) sceAvPlayerPause(movie.player);
        else sceAvPlayerResume(movie.player);
#else
        if (movie.paused) movie.pause_at=now;
        else movie.start+=now-movie.pause_at;
#endif
        movie.last_frame=now;
    }
    if (!movie.paused && (now-movie.last_frame>5000 || !decode(now))) return false;
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    if (movie.visible) SDL_RenderCopy(renderer,movie.texture,NULL,NULL);
    return true;
}
