#pragma once
#include <math.h>
#include <stddef.h>
#include <string.h>
#include <stdint.h>

// Synthesize accompaniment and vocals on a shared 44.1 kHz timeline.
// Patch times are in seconds. Event offsets use MIDI ticks.
enum { SAMPLE_RATE=44100, SAMPLE_COUNT=(MIDI_TICKS/MIDI_TPQ*SAMPLE_RATE*5+10)/11, WAVE_LIMIT=6*SAMPLE_RATE };
static const double tau=6.283185307179586, beatSeconds=60./132.;
// One group is approximately sixteen beats. Three slots cover the band
// calculation without retaining three more song-length scratch arrays.
enum { block=(SAMPLE_RATE+100)/200, blocks=(SAMPLE_COUNT+block-1)/block,
       INTRO_BLOCKS=2560, INTRO_COUNT=INTRO_BLOCKS*block,
       SPAN=1451*block, SLICES=(SAMPLE_COUNT+SPAN-1)/SPAN, SLOTS=3,
       VOCAL_FIRST=3 };
typedef short PCM[SAMPLE_COUNT][2];
typedef struct {
    float mix[2][SAMPLE_COUNT], send[2][SAMPLE_COUNT], voice[SAMPLE_COUNT];
    float stems[3][SLOTS][SPAN];
    int consumed,sungTo[3];
} SynthWork;
#ifdef _WIN32
#include <windows.h>
// Allocate the large sample arrays once audio starts. Only the PCM is
// needed during playback, so release the mix buffers after synthesis.
static PCM *pcmBuffer;
static SynthWork *work;
#define pcm (*pcmBuffer)
#else
#include <pthread.h>
#include <sched.h>
static pthread_t singers[3];
static PCM pcm;
static SynthWork scratch, *work=&scratch;
#endif
#define dry (work->mix)
#define sendBus (work->send)
#define wave (work->voice)

// The route byte carries the port, track and channel.
// Keep the track-major note-on order within each patch for repeatable picks.
enum { STRINGS, HARPS, BELLS, WIRES, GUITAR, RHYTHM_GUITAR, PICK_BASS, PIPES, REEDS, MELODY, PERC };
typedef struct {
    unsigned tick;
    unsigned short duration;
    unsigned char pitch, velocity, route, bank, done;
} MidiEvent;
static MidiEvent events[EVENT_COUNT];

static void loadEvents(void){
    unsigned ticks[8]={0};
    for(int i=0;i<EVENT_COUNT;i++){
        const unsigned char *v=eventColumns+i;
        MidiEvent *e=events+i;
        e->route=v[6*EVENT_COUNT];
        int track=(e->route>>4)&7, channel=(e->route&15)+1;
        e->tick=(ticks[track]+=v[0]+256*v[EVENT_COUNT]);
        e->duration=v[2*EVENT_COUNT]+256*v[3*EVENT_COUNT];
        e->pitch=v[4*EVENT_COUNT]; e->velocity=v[5*EVENT_COUNT];
        static const unsigned char patches[]={MELODY,WIRES,PIPES,BELLS,GUITAR,RHYTHM_GUITAR,PICK_BASS,PERC};
        e->bank=patches[track];
        if(track==1 && (channel==2 || channel==3))e->bank=HARPS;
        if(track==2 && (channel==4 || channel==9))e->bank=REEDS;
        if(track==2 && (channel==14 || channel==7))e->bank=STRINGS;
        e->done=0;
    }
}

static __attribute__((noinline)) double cap(double x) { return x<1 ? x : 1; }
static int onset(const MidiEvent *e) {
    return (int)((double)e->tick/MIDI_TPQ*beatSeconds*SAMPLE_RATE+.5);
}
static void mixSample(int i, double x, double pan, double rev) {
    double l=x*(pan>0 ? 1-pan : 1), r=x*(pan<0 ? 1+pan : 1);
    dry[0][i]+=l; dry[1][i]+=r;
    sendBus[0][i]+=l*rev; sendBus[1][i]+=r*rev;
}

typedef struct {
    int id;
    double gain, hp, lp, length, decay, pan, reverb;
    double startHz, endHz, sweep, bodyDecay, bodyGain, bodyReverb;
} Drum;

static unsigned synthSeed;
static double noiseSample(unsigned *seed){
    *seed=*seed*16807ULL%2147483647;
    return *seed/1073741823.5-1.;
}
static double synthNoise(void){return noiseSample(&synthSeed);}

static int accentAt(unsigned tick){
    return (tick>=46*MIDI_TPQ && tick<96*MIDI_TPQ &&
            (tick+2*MIDI_TPQ)%(16*MIDI_TPQ)<2*MIDI_TPQ) ||
           (tick>=214*MIDI_TPQ && tick<216*MIDI_TPQ);
}

static void drums(void) {
    // Only percussion instruments present in this MIDI. Preserve the
    // order of the original noise generator from the drum kit through the picks.
    static const Drum kit[]={
        {35,.58,1150,4350,.027,.009,0,0,220,69,.012,.087,.382,0},
        {42,.405,4140,9200,.12,.021,.26,.125,0,0,0,0,0,0},
        {51,.36,3360,8290,1.48,.354,.46,.23,0,0,0,0,0,0},
        {49,.32,3290,9200,2.15,.57,-.32,.24,0,0,0,0,0,0},
        {38,.534,825,6130,.36,.065,0,.25,260,170,.019,.057,.208,0},
        {41,.198,470,4300,.22,.032,-.24,.12,188.68,106,.035,.11,.26,.14},
        {45,.198,470,4300,.22,.032,-.048,.12,0,0,.035,.11,.21,.14},
        {48,.198,470,4300,.22,.032,.096,.12,0,0,.035,.11,.21,.14},
        {50,.198,470,4300,.22,.032,.192,.12,0,0,.035,.11,.21,.14}
    };
    // The extra resonance is a second mode of the same floor-tom hits.
    static const Drum accentTom={41,.438,2260,8900,.24,.074,-.09,.21,147,70,.021,.169,.346,.03};
    const unsigned count=sizeof kit/sizeof kit[0];
    for(unsigned k=0;k<=count;k++){
        int extra=k==count;
        unsigned saved=synthSeed;
        const Drum *d=extra?&accentTom:kit+k;
        double rise=extra?.037:.0007;
        int body=(int)ceil(d->bodyDecay*5.*SAMPLE_RATE);
        double phase=0, startHz=d->startHz, endHz=d->endHz;
        if(d->bodyDecay && !endHz){
            endHz=106*pow(2,(d->id-41)/12.);
            startHz=endHz*1.78;
        }
        for(int i=0;i<body;i++){
            double t=(double)i/SAMPLE_RATE;
            phase+=tau*(endHz+(startHz-endHz)*exp(-t/d->sweep))/SAMPLE_RATE;
            double tone=sin(phase)*1.5+(d->id==35?.45*sin(phase*2):0);
            wave[i]=tanh(tone)*exp(-t/d->bodyDecay)*cap(t/rise)*d->bodyGain/118;
        }
        double lp=1-exp(-tau*d->lp/SAMPLE_RATE), hp=1-exp(-tau*d->hp/SAMPLE_RATE);
        double loss=exp(-1./(d->decay*SAMPLE_RATE));
        int len=(int)ceil(d->length*SAMPLE_RATE);
        for(int j=0;j<EVENT_COUNT;j++){
            const MidiEvent *e=events+j;
            if(e->bank!=PERC || e->pitch!=d->id || (extra && !accentAt(e->tick)))continue;
            int at=onset(e);
            double velocity=e->velocity;
            if(extra && e->tick%MIDI_TPQ==0)velocity*=.67;
            for(int i=0;i<body && at+i<SAMPLE_COUNT;i++)
                mixSample(at+i,wave[i]*velocity,0,d->bodyReverb);
            double a=0,b=0,c=0,y=0,u=0,amp=d->gain*e->velocity/110.;
            for(int i=0;i<len && at+i<SAMPLE_COUNT;i++){
                double x=synthNoise();
                a+=lp*(x-a); b+=lp*(a-b); y+=lp*(b-y);
                c+=hp*(y-c); u+=.55*((y-c)-u);
                mixSample(at+i,(y-c+u*.69)*amp,d->pan,d->reverb);
                amp*=loss;
            }
        }
        // Preserve the original noise sequence for later string transients.
        if(extra)synthSeed=saved;
    }
}

// Sustained string patch. Two detuned, band-limited pulse oscillators
// feed a state-variable low-pass filter with a decaying cutoff.
static double phaseHash(double n){
    double x=sin(n*91.7+1.3)*43758.5;
    return x-floor(x);
}
static double saw(double p,double d){
    double x=2*p-1;
    if(p<d){double a=p/d-1;return x+a*a;}
    if(p>1-d){double a=(p-1)/d+1;return x-a*a;}
    return x;
}
static int padWave(int pitch,double hz,double gate){
    int len=(int)ceil((gate+.52*2.5)*SAMPLE_RATE);
    if(len>WAVE_LIMIT)len=WAVE_LIMIT;
    double phases[]={phaseHash(pitch),phaseHash(pitch*.73)};
    double step[]={hz*pow(2,10./1200)/SAMPLE_RATE,hz*pow(2,-10./1200)/SAMPLE_RATE};
    double low=0,band=0,k=0,decay=1,fall=exp(-1./(4*SAMPLE_RATE));
    for(int i=0;i<len;i++){
        double t=(double)i/SAMPLE_RATE;
        if(!(i%16)){
            double cutoff=2100*pow(2,.5*exp(-t/.26));
            k=2*sin(.5*tau*cutoff/SAMPLE_RATE);
        }
        double x=0,width=.46+.17*sin(t*6.9);
        for(int j=0;j<2;j++){
            phases[j]+=step[j];
            if(phases[j]>=1)phases[j]-=1;
            double q=phases[j]+width;
            if(q>=1)q-=1;
            x+=.5*(saw(phases[j],step[j])-saw(q,step[j]));
        }
        low+=k*band;
        band+=k*(x-low-band);
        double env=cap(t/.16)*(.79+.21*decay);
        if(t>gate)env*=exp(-(t-gate)/.52*2.3);
        wave[i]=low*env;
        decay*=fall;
    }
    return len;
}

static int stringWave(int p,double hz,double gate,int type){
    static const double pluck[]={0,.195,0,.136,.124,.088,.177};
    static const double body[]={0,1.36,.24,.51,2.26,1.67,.92};
    int harp=type==HARPS, bell=type==BELLS, wire=type==WIRES, lead=type==GUITAR;
    int guitar=lead || type==RHYTHM_GUITAR, bass=type==PICK_BASS, high=p>81;
    double decay=body[type]*pow(2,((bass?38:66)-p)/38.);
    double damp=harp?.41:bell?.075:bass?.022:guitar?.058:high?.053:.049;
    double rise=harp?.004:high?.011:bass?.002:wire?.004:.005;
    int len=(int)ceil(fmin(gate+5*damp,6*decay)*SAMPLE_RATE);
    if(len>WAVE_LIMIT)len=WAVE_LIMIT;
    for(int i=0;i<len;i++)wave[i]=0;
    // The excitation and pickup each suppress different string partials.
    int harmonics=bell?3:bass?21:guitar?36:18;
    for(int h=1;h<=harmonics && h*hz<10400;h++){
        static const double ratio[]={0,1,2.76,5.4}, weight[]={0,1,.12,.06};
        double w=tau*hz/SAMPLE_RATE*(bell?ratio[h]:h*(1+(wire?.000019:guitar?.00000052:.000003)*h*h));
        double amp=bell?weight[h]:sin(tau*.5*h*pluck[type])/sin(tau*.5*pluck[type])/
                   pow(h,harp?1.55:wire?1.24:bass?1.29:1.39);
        if(guitar)amp*=h==1?1.05:.49+.48*sin(tau*.5*h*(lead?.178:.146));
        if(bass && h==1)amp*=p<29?.24:.87;
        double c=2*cos(w),r=exp(-(1+.11*h+(guitar?.004:bass?.017:.036)*h*h)/(SAMPLE_RATE*decay));
        double last=-sin(w),z=0;
        for(int i=0;i<len && fabs(amp)>.00035;i++){
            double next=c*z-last;
            last=z; z=next;
            wave[i]+=z*amp;
            amp*=r;
        }
    }
    double env=1,loss=exp(-1/(SAMPLE_RATE*damp)),pick=0,hp=0,lo=0,speaker=0,dc=0;
    for(int i=0;i<len;i++){
        double x=wave[i];
        if(!bell && i<540){
            pick+=.42*(synthNoise()-pick);
            double r=1-i/540.;
            x+=pick*(harp?.32:bass?.134:wire?.1:.178)*r*r*r;
        }
        if(guitar){
            // Pre-emphasize only the driven path. Keep the direct fundamental.
            hp+=.027*(x-hp);
            double driven=tanh((x-hp*.67)*(lead?2.28:1.87));
            lo+=.49*(.68*driven+.32*x-lo);
            speaker+=.5*(lo-speaker);
            dc+=.0041*(speaker-dc);
            x=speaker-dc+.16*(lo-speaker);
        }else if(bass)x=tanh(1.15*x);
        if(i>gate*SAMPLE_RATE)env*=loss;
        wave[i]=x*cap(i/(SAMPLE_RATE*rise))*env*cap((len-i)/245.);
    }
    return len;
}

static int organWave(double hz,double gate,int pipe){
    int len=(int)ceil((gate+(pipe?.26:.67))*SAMPLE_RATE);
    if(len>WAVE_LIMIT)len=WAVE_LIMIT;
    double f=tau*hz/SAMPLE_RATE;
    for(int i=0;i<len;i++){
        double x=i*f,t=(double)i/SAMPLE_RATE;
        double y=sin(x)+.37*sin(2*x)+.23*sin(3*x)+.1*sin(4*x);
        y+=pipe?.115*sin(.5*x):.51*sin(1.005*x)+.33*sin(3.009*x)+.14*sin(5*x);
        wave[i]=y*cap(t/(pipe?.014:.061))*(t<=gate?1:exp((gate-t)/(pipe?.047:.124)));
    }
    return len;
}

static void instrument(int bank){
    int type=bank, pipe=type==PIPES, organ=pipe||type==REEDS;
    int harp=type==HARPS,bell=type==BELLS,lead=type==GUITAR,bass=type==PICK_BASS;
    int guitar=lead || type==RHYTHM_GUITAR, pad=type==STRINGS;
    int echo=(int)(beatSeconds*(guitar?.5:.75)*SAMPLE_RATE+.5);
    for(int j=0;j<EVENT_COUNT;j++){
        const MidiEvent *e=events+j;
        if(e->bank!=bank || e->done)continue;
        int p=e->pitch, high=p>81;
        double hz=440*pow(2,(p-69)/12.), gate=(double)e->duration/MIDI_TPQ*beatSeconds;
        int len=pad?padWave(p,hz,gate):organ?organWave(hz,gate,pipe):stringWave(p,hz,gate,type);
        double pan=pad?.18:organ?(pipe?-.24:p%2?-.4:.37):
                   bass?0:lead?-.43:guitar?.45:(p%2?-.5:.5)+(bell?.18:0);
        double send=pad?.62:organ?(pipe?.4:.51):bass?0:guitar?.25:harp?.53:high?.15:.27;
        double echoGain=harp?.22:guitar?.105:bell?.09:.064;
        for(int n=j;n<EVENT_COUNT;n++){
            MidiEvent *v=events+n;
            if(v->pitch!=p || v->duration!=e->duration || v->bank!=bank)continue;
            v->done=1;
            int at=onset(v);
            int accent=guitar && accentAt(v->tick);
            double body=0,b=(double)v->tick/MIDI_TPQ;
            double level=harp?.04:bell?.0415:bass?.142:lead?.045:guitar?.052:p>87?.029:high?.047:
                         b>=96&&b<128?.039:b>=200?.034:.042;
            double gain=pad?.059*pow(v->velocity/110.,1.3):
                        organ?(pipe?.036:.025)*v->velocity/79:
                        level*pow(v->velocity/85.,1.1)*(b>=139&&b<144?.81:1);
            for(int i=0;i<len && at+i<SAMPLE_COUNT;i++){
                double x=wave[i]*gain;
                if(bass || pad){
                    double rem=1.-((at+i)*11%(5*SAMPLE_RATE))/(5.*SAMPLE_RATE);
                    x*=1-(pad?.16:.24)*rem*rem;
                }
                if(accent){
                    body+=.28*(x-body);
                    x=x*(1.105+.31*cap((double)i/1730))+1.13*(x-body);
                }
                mixSample(at+i,x,pan,send);
                if(!organ && !pad && !bass && at+i+echo<SAMPLE_COUNT)
                    mixSample(at+i+echo,x*echoGain,-pan*1.57,.11);
            }
        }
    }
}

static void stereoMix(int c,int end){
    static const short taps[2][4]={{1310,1636,1813,1927},{1354,1557,1848,1980}};
    float *v=sendBus[c], *out=dry[c];
    double hp=0;
    for(int i=1500;i<end;i++){
        double t=i-SAMPLE_RATE*(.021+.0027*sin((double)i/SAMPLE_RATE*2.67+(c?2.8:0)));
        int k=(int)t;
        double x=v[k]+((double)v[k+1]-v[k])*(t-k);
        hp+=.033*(x-hp);
        out[i]+=(x-hp)*1.52;
    }
    // The mono scratch buffer can now be reused for each comb delay.
    for(int n=0;n<4;n++){
        int size=taps[c][n],pos=0;
        for(int i=0;i<size;i++)wave[i]=0;
        double lp=0;
        for(int i=0;i<end;i++){
            double y=wave[pos];
            lp+=.46*(y-lp);
            wave[pos]=v[i]+lp*.78;
            out[i]+=y*.285;
            if(++pos==size)pos=0;
        }
    }
    double z=0,u=0,dc=0;
    for(int i=0;i<end;i++){
        z+=.79*(out[i]-z);
        u+=.79*(z-u);
        dc+=.0024*(u-dc);
        out[i]=u-dc;
    }
}

static void waitSamples(const int *ptr,int n) {
    while(__atomic_load_n(ptr,__ATOMIC_ACQUIRE)<n) {
#ifdef _WIN32
        Sleep(1);
#else
        sched_yield();
#endif
    }
}

#include "voice.h"

// Stream the stereo limiter one 221-sample window behind the vocal bus.
// Advancing the clock here publishes only complete, immutable PCM blocks.
typedef struct {
    double env,gain,target;
    int next;
} MixCursor;

static int pcmReady;
static void masterMix(MixCursor *cursor,int first,int end) {
    int final=end==SAMPLE_COUNT;
    int total=final?blocks+1:end/block;
    double gain=cursor->gain,env=cursor->env;
    for(int k=cursor->next;k<total;k++){
        double peak=0;
        for(int i=k*block;i<(k+1)*block && i<SAMPLE_COUNT;i++){
            double ramp=((double)i/SAMPLE_RATE/beatSeconds-13)/19;
            double width=.061+.209*(ramp>0?cap(ramp):0);
            double side=((double)dry[0][i]-dry[1][i])*width;
            double v=wave[i];
            env+=(fabs(v)-env)*(.00028+(fabs(v)>env?.0018:0));
            // The final four bars fade after the first response.
            double fade=cap((SAMPLE_COUNT-1-i)/(SAMPLE_RATE*16*beatSeconds));
            for(int c=0;c<2;c++){
                float sample=dry[c][i]+(c?-side:side);
                double vocal=v+voiceLag(i-(c?1186:825))*.16+
                             voiceLag(i-10023-c*279)*.105+voiceLag(i-20046)*.04;
                dry[c][i]=(sample*(.94-.98*env)+vocal*1.12)*1.19*fade;
                double x=fabs(dry[c][i]);
                if(x>peak)peak=x;
            }
        }
        double target=cap(.784/(peak+1e-8));
        if(!k)gain=target;
        else {
            double next=fmin(fmin(cursor->target,target),gain+.015);
            if(k>first)for(int j=0,i=(k-1)*block;j<block && i<SAMPLE_COUNT;j++,i++){
                double g=gain+(next-gain)*((double)j/block);
                for(int c=0;c<2;c++){
                    float sample=dry[c][i]*g;
                    pcm[i][c]=(short)floor(sample*32767.+.5);
                }
            }
            gain=next;
        }
        cursor->target=target;
    }
    cursor->env=env;
    cursor->gain=gain;
    cursor->next=total;
    int upto=final?SAMPLE_COUNT:(total-1)*block;
    if(first<=0 || upto>INTRO_COUNT) {
        __atomic_store_n(&pcmReady,upto,__ATOMIC_RELEASE);
    }
}

// Advance each stage only as far as its entire look-ahead is available.
// Carry the envelope, side-chain, filter and limiter state across every cut.
static void mixSingers(MixCursor *cursor,int first) {
    float *a=sendBus[0], *b=sendBus[1], *v=wave;
    enum { step=882, levelsCount=(SAMPLE_COUNT+step-1)/step };
    static double levels[levelsCount+1];
    int k=0,applied=0,mixed=0;
    double lev=0,low=0,ess=0,peak=0,mask=0;
    for(int slice=VOCAL_FIRST-1;slice<SLICES;slice++) {
        int final=slice==SLICES-1;
        int end=final?SAMPLE_COUNT:(slice+1)*SPAN;
        if(slice>=VOCAL_FIRST){
            int slot=slice%SLOTS;
            for(int n=0;n<3;n++)waitSamples(&work->sungTo[n],slice+1);
            for(int i=slice*SPAN,j=0;i<end;i++,j++)
                v[i]=(double)work->stems[0][slot][j]+work->stems[1][slot][j]+.28*work->stems[2][slot][j];
            __atomic_store_n(&work->consumed,slice+1,__ATOMIC_RELEASE);
        }
        // The 20 ms gain estimate uses 291 samples of history and 1174
        // samples of look-ahead. Keep that history in the raw vocal buffer.
        for(;k<levelsCount && (final || k*step+1174<=end);k++){
            int i=k*step;
            double pos=fmax(0,((double)i/SAMPLE_RATE-28-.01)*25);
            double db=-42+2*contour(1,pos);
            double sum=0;
            int count=0;
            for(int j=i-291;j<i+1174;j++)if(j>=0&&j<SAMPLE_COUNT){
                sum+=(double)v[j]*v[j];
                count++;
            }
            double gain=pow(10,(db+.25)*.05)/sqrt(.000025+sum/count);
            levels[k]=pow(fmin(2.35,fmax(.14,gain)),.92);
        }
        if(final)levels[levelsCount]=levels[levelsCount-1];
        if(!applied)lev=levels[0];
        int upto=final?SAMPLE_COUNT:(k-1)*step;
        for(;applied<upto;applied++){
            int i=applied,index=i/step;
            lev+=((levels[index]+(levels[index+1]-levels[index])*((double)i/step-index))-lev)*.0032;
            double y=v[i]*lev;
            low+=.405*(y-low);
            double h=y-low,p=h*h;
            ess+=(p-ess)*(p>ess?.0043:.00091);
            peak=fmax(p,.9935*peak);
            a[i]=h;
            b[i]=fmax(0,fmin(.74,fmax((ess-.00144)*108,(peak-.012)*14)));
            v[i]=y;
        }
        int stop=final?SAMPLE_COUNT:applied-66;
        for(;mixed<stop;mixed++){
            int i=mixed;
            double target=fmax(b[i],i+66<SAMPLE_COUNT?b[i+66]:0);
            mask+=(target-mask)*(target>mask?.035:.0043);
            double edge=2.*a[i]-(i?a[i-1]:0)-(i+1<SAMPLE_COUNT?a[i+1]:0);
            v[i]=(v[i]-mask*a[i]-.071*mask*edge)*.977;
        }
        masterMix(cursor,first,mixed);
    }
}

// -1 builds the intro, INTRO_BLOCKS the continuation, 0 the whole reference.
static __attribute__((noinline)) void synthesize(int first){
#ifdef _WIN32
    if (!pcmBuffer) pcmBuffer=VirtualAlloc(NULL,sizeof *pcmBuffer,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    work=VirtualAlloc(NULL,sizeof *work,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if (!pcmBuffer || !work) ExitProcess(ERROR_NOT_ENOUGH_MEMORY);
#else
    for(int c=0;c<2;c++)
        for(int i=0;i<SAMPLE_COUNT;i++)dry[c][i]=sendBus[c][i]=0;
#endif
    int intro=first<0;
    if(!intro) {
        work->consumed=VOCAL_FIRST;
        for(int j=0;j<3;j++)work->sungTo[j]=VOCAL_FIRST;
        startSingers();
    }
    loadEvents();
    synthSeed=7;
    // The kit establishes the noise sequence used by the later string picks.
    drums();
    // Until beat 32 only the harp, reeds and kit occur. Re-rendering
    // those parts for the suffix preserves the pick noise, all delay
    // lines and limiter history without storing a second copy of them.
    int end=intro?INTRO_COUNT+block:SAMPLE_COUNT;
    for(int bank=STRINGS;bank<MELODY;bank++)
        if(!intro || bank==HARPS || bank==REEDS)instrument(bank);
    stereoMix(0,end);
    stereoMix(1,end);
    MixCursor cursor={0};
    memset(wave,0,sizeof(float)*VOCAL_FIRST*SPAN);
    if(intro) masterMix(&cursor,first,end);
    else {
        mixSingers(&cursor,first);
#ifndef _WIN32
        for(int n=0;n<3;n++)pthread_join(singers[n],NULL);
#endif
    }
#ifdef _WIN32
    VirtualFree(work,0,MEM_RELEASE);
    work=NULL;
#endif
}
#undef dry
#undef sendBus
#undef wave
