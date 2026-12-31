// The sample timeline and the animation share the same loop.
#include <mmsystem.h>
#include "synth.h"

static HWAVEOUT device;
// The intro and every finished group can be queued without reusing a
// live header. Zero is the last suffix and one is the subsequent full loop.
static WAVEHDR queue[3+SLICES];
static int nextSlot,queuedThrough;
static unsigned firstSample,driverAhead;
static ULONGLONG playedSamples;
static int calibrate,pending;
enum { APPEND_MIX=1, DEFER_SEEK };
static int audioTime(double *position);

// Only the mixer writes this counter. Publishing a stage transfers ownership
// of the corresponding arrays, then the intro, then the rest of the PCM.
enum { ART_READY=1, INTRO_READY, ALL_READY };
static int rendered;
static void publish(int stage) { __atomic_store_n(&rendered,stage,__ATOMIC_RELEASE); }
static int ready(int stage) { return __atomic_load_n(&rendered,__ATOMIC_ACQUIRE)>=stage; }
static void awaitStage(int stage) { while(!ready(stage)) Sleep(1); }

static void flushAudio(void) {
    if (!device) return;
    waveOutReset(device);
    for (int k=0;k<3+SLICES;k++) {
        if (queue[k].dwFlags&WHDR_PREPARED)
            waveOutUnprepareHeader(device,queue+k,sizeof(WAVEHDR));
    }
}
static void closeAudio(void) {
    if (device) {
        flushAudio();
        waveOutClose(device);
        device=NULL;
    }
}
static void pauseAudio(int pause) {
    if (!pause && pending==DEFER_SEEK) return;
    if (device && (pause ? waveOutPause(device) : waveOutRestart(device))!=MMSYSERR_NOERROR)
        closeAudio();
    if (device && !pause && calibrate) {
        // Wine can report the end of a prefilled hardware buffer immediately
        // on restart. Measure the initial lead once per queue, never on resume.
        double initial;
        calibrate=0;
        if (audioTime(&initial) && playedSamples>SAMPLE_RATE/50 && playedSamples<SAMPLE_RATE/3)
            driverAhead=(unsigned)playedSamples;
    }
}
static void enqueue(int slot,unsigned from,unsigned to) {
    WAVEHDR *h=queue+slot;
    h->lpData=(char*)(pcm+from);
    h->dwBufferLength=(to-from)*sizeof pcm[0];
    h->dwLoops=slot==1?0xffffffff:0;
    h->dwFlags=slot==1?WHDR_BEGINLOOP|WHDR_ENDLOOP:0;
    if (waveOutPrepareHeader(device,h,sizeof *h) || waveOutWrite(device,h,sizeof *h))
        closeAudio();
}
static int availablePCM(void) {
    return __atomic_load_n(&pcmReady,__ATOMIC_ACQUIRE);
}
// Only the consumer thread submits WAVEHDRs. Adjacent groups that became
// available while paused share one header. A seek invalidates the old queue.
static void appendPCM(int end) {
    if(end<=queuedThrough)return;
    if(end==SAMPLE_COUNT) {
        pending=0;
        if (queuedThrough || once) enqueue(0,queuedThrough,end);
        if (device && !once) enqueue(1,0,end);
    } else {
        pending=APPEND_MIX;
        enqueue(nextSlot++,queuedThrough,end);
    }
    queuedThrough=end;
}
static int waitingForMix(int paused) {
    if (pending!=DEFER_SEEK) return 0;
    int end=availablePCM();
    if(end<SAMPLE_COUNT && end-queuedThrough<SAMPLE_RATE*2)return 1;
    // Wine may let an empty device run while the producer is busy.
    // Reassert pause immediately before submitting the requested position.
    pauseAudio(1);
    if (!device) return 1;
    appendPCM(end);
    if (!paused) pauseAudio(0);
    return 0;
}
static void seekAudio(double seconds,int paused) {
    if (!device) return;
    flushAudio();
    pauseAudio(1);
    if (!device) return;
    playedSamples=0;
    driverAhead=0;
    calibrate=1;
    firstSample=(unsigned)(seconds*SAMPLE_RATE);
    if (firstSample>=SAMPLE_COUNT) firstSample=0;
    queuedThrough=firstSample;
    nextSlot=2;
    // Keep the window interactive while the requested sound is pending.
    pending=DEFER_SEEK;
    waitingForMix(paused);
}
static int audioTime(double *position) {
    if (!device) return 0;
    if (pending==APPEND_MIX) {
        appendPCM(availablePCM());
        if (!device) return 0;
    }
    if (once && (queue[0].dwFlags&WHDR_DONE)) {
        *position=period;
        return 1;
    }
    MMTIME stamp={.wType=TIME_SAMPLES};
    if (waveOutGetPosition(device,&stamp,sizeof stamp)) return 0;
    DWORD low, num=1, den=1;
    switch (stamp.wType) {
        case TIME_SAMPLES: low=stamp.u.sample;break;
        case TIME_BYTES: low=stamp.u.cb;den=sizeof pcm[0];break;
        case TIME_MS: low=stamp.u.ms;num=SAMPLE_RATE;den=1000;break;
        default: return 0;
    }
    // Unwrap the driver's DWORD before converting to frames. The previous
    // frame count gives the nearest epoch even if the driver changes units.
    const ULONGLONG wrap=1ULL<<32;
    ULONGLONG prev=playedSamples*den/num;
    ULONGLONG raw=(prev & ~(wrap-1)) | low;
    if (raw+wrap/2<prev) raw+=wrap;
    else if (raw>=wrap && raw>prev+wrap/2) raw-=wrap;
    playedSamples=raw*num/den;
    ULONGLONG at=(playedSamples>driverAhead?playedSamples-driverAhead:0)+firstSample;
    if (once && at>=SAMPLE_COUNT) *position=period;
    else *position=(at%SAMPLE_COUNT)/(double)SAMPLE_RATE;
    return 1;
}
static void openAudio(void) {
    WAVEFORMATEX format={WAVE_FORMAT_PCM,2,SAMPLE_RATE,SAMPLE_RATE*4,4,16,0};
    if (waveOutOpen(&device,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR)
        device=NULL;
}

static void startAudio(void) {
    awaitStage(INTRO_READY);
    seekAudio(0,1);
}
