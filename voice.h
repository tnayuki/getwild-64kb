#pragma once
// Both verses use the same millisecond timing for formants and pitch bends.

enum { VCOUNT=VOICE_EVENTS, BENDS=VOICE_BENDS, SHAPE=VOICE_SHAPE, CTRL_OFFSET=10*VCOUNT, AIR_OFFSET=CTRL_OFFSET+3*BENDS };
_Static_assert(sizeof voiceData==AIR_OFFSET+2*SHAPE,"Unexpected voice score");

typedef struct {
    short length,voice,hiss,hz,closure,mouth;
} Onset;
static const Onset onsetSettings[]={
    {0,1000,0,0,0,-1},
    {69,0,270,2310,560,1},
    {60,0,280,4600,550,3},
    {57,0,160,1350,660,4},
    {87,0,240,6510,0,1},
    {89,0,240,3990,0,1},
    {62,95,156,2100,0,-1},
    {67,76,128,2450,0,2},
    {88,0,290,3760,320,1},
    {69,0,280,5390,260,1},
    {51,210,126,2000,610,2},
    {42,220,160,3870,550,3},
    {52,230,106,1160,620,4},
    {73,390,180,4860,150,1},
    {67,600,0,0,0,5},
    {69,610,0,0,0,6},
    {33,220,39,1650,650,3},
    {65,760,0,0,0,1},
    {69,690,0,0,0,2},
    // A short, voiced release on the rounded /o/ in "yozora".
    {72,185,520,4500,240,4}
};
static const short voiceFormants[][5]={
    {802,1185,2930,3350,4650},
    {296,2350,2890,3540,4590},
    {316,1360,2270,3120,4810},
    {582,1870,2630,3160,4650},
    {522,968,2740,3340,4500},
    {279,1260,2200,3270,4190},
    {260,990,2200,3220,4190},
    {350,1550,2600,3350,4200}
};
static const short voiceProfiles[][5]={
    {980,-608,172,-84,44},
    {1000,-670,422,-163,61},
    {1000,-194,213,-82,32},
    {1000,-442,224,-139,48},
    {1000,-714,124,-88,34},
    {1000,-568,345,-175,104}
};

typedef struct {
    double s,a,e,end,close,shade,gain;
    int m,v,free,linked,aspirate;
    const Onset *c;
    int control,count;
} VoiceEvent;
typedef struct { double time; int value; } Bend;
static VoiceEvent sung[VCOUNT+1];
static Bend bends[BENDS+1];

static double limitVoice(double a) {return a<0?0:cap(a);}
static double contour(int col,double z) {
    int k=(int)z;
    if(k<0 || k>=SHAPE)return 0;
    const unsigned char *v=voiceData+AIR_OFFSET+col*SHAPE+k;
    double w=z-k;
    return v[0]*(1-w)+(k+1<SHAPE?v[1]*w:0);
}

static void voicePart(int lo,int hi,int part,int *point) {
    int ms=0;
    for(int i=lo;i<hi;i++) {
        VoiceEvent *n=sung+i;
        const unsigned char *p=voiceData+i;
        ms+=p[0]+256*p[VCOUNT];
        n->a=ms/1000.;
        n->e=(ms+p[2*VCOUNT]+256*p[3*VCOUNT])/1000.;
        n->m=p[4*VCOUNT];
        n->v=p[5*VCOUNT]&7;
        int id=p[5*VCOUNT]>>3;
        n->aspirate=id==6 || id==7;
        n->shade=.022*sin((i-lo)*8.03+p[6*VCOUNT]);
        n->gain=(p[8*VCOUNT]+256*p[9*VCOUNT])/1000.;
        const Onset *c=n->c=onsetSettings+id;
        double length=c->length/1000.;
        double gap=i==lo?1:n->a-n[-1].e;
        double lead=fmin(length*(gap<.047?.69:1),i==lo?1:(n->a-n[-1].a)*.54);
        n->s=n->a-lead;
        n->end=n->a+fmin((n->e-n->a)*.36,(length-lead)*.42);
        n->close=n->s+(n->end-n->s)*(c->closure/1000.);
        n->free=gap>.068;
        n->linked=0;
        if(i>lo)n[-1].linked=gap<.07;
        n->control=*point;
        n->count=p[7*VCOUNT];
        int time=ms;
        for(int j=0;j<n->count;j++) {
            int k=(*point)++;
            const unsigned char *q=voiceData+CTRL_OFFSET+k;
            time+=q[0]+256*q[BENDS];
            bends[k]=(Bend){time/1000.,(signed char)q[2*BENDS]};
        }
    }

    static const short bandwidth[]={103,136,183,240,315};
    double y1[5]={0},y2[5]={0},F[5],A[5]={0},B[5],C[5],bw[5];
    for(int j=0;j<5;j++){
        F[j]=voiceFormants[0][j];
        bw[j]=exp(-.5*tau*bandwidth[j]/SAMPLE_RATE);
    }
    double breath=0,noiseMix=0,pressure=1,tilt=0,friction=0,cycle=1,drift=0,motion=0,vel=0;
    double air=0,hp=0,wisp=0,ph=0,lp=sung[lo].m,env=0,ne=0,noise1=0,noise2=0,na=0,nb=0,nc=0;
    double dt=0,prev=0,jitter=0,air0=0,air1=0,artic=0,fz=0,fl=0,detail=0,brill=0,edge=0;
    int k=lo,ci=0;
    int i0=(int)floor((sung[lo].s-.023)*SAMPLE_RATE);
    int end=(int)ceil((sung[hi-1].e+.095)*SAMPLE_RATE);
    if(i0<0)i0=0;
    if(end>SAMPLE_COUNT)end=SAMPLE_COUNT;
    unsigned seed=77+part;
    for(int slice=VOCAL_FIRST;slice<SLICES;slice++){
        int slot=slice%SLOTS,base=slice*SPAN;
        waitSamples(&work->consumed,slice-SLOTS+1);
        float *out=work->stems[part][slot];
        memset(out,0,SPAN*sizeof(*out));
        int stop=end<base+SPAN?end:base+SPAN;
        for(int i=i0>base?i0:base;i<stop;i++) {
            double t=(double)i/SAMPLE_RATE;
            while(k<hi-1 && t>=sung[k+1].s){
                k++;ci=0;
                if(sung[k].s-sung[k-1].e>.09)lp=sung[k].m-.56;
            }
            const VoiceEvent *n=sung+k;
            const Onset *c=n->c;
            int on=t>=n->s && t<n->e,pre=t<n->end,closed=t<n->close;
            if(!(i%32)||i==i0){
                double ct=0;
                if(n->count){
                    const Bend *u=bends+n->control;
                    while(ci<n->count-2 && t>u[ci+1].time)ci++;
                    const Bend *a=u+ci,*b=a+(n->count>1);
                    double x=b->time>a->time?limitVoice((t-a->time)/(b->time-a->time)):0;
                    ct=a->value+(b->value-a->value)*x;
                }
                const VoiceEvent *next=n+1;
                double age=fmax(0,t-n->a),tail=n->e-t;
                double release=n->linked?0:limitVoice(1-tail/.108);
                double start=n->free?exp(-age/.036):0;
                double into=n->linked?limitVoice(1-(next->s-t)/(next->c->length?.026:.056)):0;
                double hold=limitVoice((age-.138)/.212)*limitVoice((tail+.035)/.13);
                double vib=hold*(.086+.031*cos(11*t))*sin(32.6*t+.52*sin(t*6.12));
                double pitch=n->m+fmax(-1.2,ct/94)-.24*start-.31*release*release+vib+
                             (into?into*into*(next->m-n->m)*.31:0);
                vel+=.099*((pitch-lp)-vel); lp+=.049*vel;
                double z=(t-28.02)*25,band=contour(0,z),power=contour(1,z);
                noiseMix=limitVoice((band-7.8)/6);
                friction=on&&!closed && c->hiss>95 && t>n->end?
                            noiseMix*noiseMix*limitVoice(1-(t-n->end)/.051):0;
                drift+=(noiseSample(&seed)*.036-drift)*.034;
                breath=.047+.058*start+.22*release+.12*limitVoice((band-4)/7);
                pressure=(1-.1*release)*(1+.025*hold*sin(32.6*t+.43))*(1-.5*noiseMix-.23*friction);
                tilt=limitVoice(.19*start+.31*release+(12-power)*.046-.025*(band-5));
                jitter+=(noiseSample(&seed)*.105-jitter)*.073;
                dt=440*pow(2,(lp+jitter-69)/12)/SAMPLE_RATE;
                int v=pre&&c->mouth>=0?c->mouth:n->v;
                int nasal=v==5||v==6, destination=v;
                double coart=0;
                if(into){
                    destination=next->c->mouth>=0?next->c->mouth:next->v;
                    coart=into*into*(next->c->length?.22:.53);
                }
                artic+=(limitVoice((power-5)/6)-artic)*.043;
                double shape=n->shade+drift+.009*sin(t*12.42);
                for(int j=0;j<5;j++){
                    double open=j==0?.061*start-.06*release+.018*hold-.023*tilt+.076*(artic-.59):0;
                    int target=voiceFormants[v][j],dest=voiceFormants[destination][j];
                    double f=(target+coart*(dest-target))*(part==2?.977:1)*(1+shape*(j<2?1:.45)+open);
                    F[j]+=(f-F[j])*(pre?.088:.043);
                    double d=tau*F[j]/SAMPLE_RATE,r=bw[j];
                    B[j]=2*r*cos(d);C[j]=-r*r;
                    double amp=voiceProfiles[v<5?v:5][j]/1000.;
                    double gain=(1-r)*2*sin(d)*amp*(nasal&&j?.26:1)*(j>1?1.04-.46*tilt:1);
                    A[j]=i==i0?gain:A[j]+(gain-A[j])*.25;
                }
                int toothed=c->hz>3000;
                double q=tau*(toothed?7800:6270)*(1+shape)/SAMPLE_RATE;
                fz=1.74*cos(q);
                detail=toothed?.63:c->hz?.31:.18;
                brill=(v==2?.04:v==1?.038:v==3||v==4?.018:.022)+.027*noiseMix+.005*start;
                if(c->hz){
                    double sweep=limitVoice((t-n->s)/(n->end-n->s+.025));
                    double f=tau*c->hz*(.95+sweep*.14+drift)/SAMPLE_RATE;
                    double r=exp(-.5*tau*c->hz*.322/SAMPLE_RATE);
                    na=2*(1-r)*sin(f);nb=2*r*cos(f);nc=-r*r;
                }
            }
            double want=on?(pre?c->voice/1000.*(closed?.53:1):n->v==7?0:n->v>=5?.67:1)*n->gain:0;
            env+=(want-env)*(on?(pre?.006:.0038):.002);
            double hiss=on && (pre||n->v==7) && !closed?c->hiss/1000.*n->gain:0;
            ne+=(hiss-ne)*(hiss>ne?(c->closure?.006:.0029):.005);
            ph+=dt;
            double pulse=prev;prev=0;
            if(ph>=1){
                ph-=1;cycle+=.29*(1+.092*noiseSample(&seed)-cycle);
                double q=ph/dt,w=cycle/sqrt(dt);
                pulse+=q*w;prev=(1-q)*w;
            }
            double noise=noiseSample(&seed),raw=pulse-sqrt(dt);
            motion+=(raw-motion)*(.855-.31*tilt);
            double source=(motion*pressure+breath*noise*(.62+ph*.76))*env+(n->aspirate?ne*noise*3.8:0);
            double x=(.018+.02*tilt)*env*sin(ph*6.283185);
            for(int j=0;j<5;j++){
                double y=A[j]*source+B[j]*y1[j]+C[j]*y2[j];
                y2[j]=y1[j];y1[j]=y;x+=y;
            }
            air+=.78*(noise-air);hp+=.81*(air-hp);wisp+=.38*(hp-wisp);
            double fr=na*hp+nb*noise1+nc*noise2;
            noise2=noise1;noise1=fr;
            fl+=.285*(fr-fl);
            edge+=.24*(detail-edge);
            double shimmer=.205*((motion*brill+hp*breath*.17)*env+hp*ne*edge)+fz*air0-.7569*air1;
            air1=air0;air0=shimmer;
            double turbulence=(hp-wisp)*(.003+.024*breath+.029*noiseMix*noiseMix);
            out[i-base]=x+shimmer+env*(raw-motion)*.005+
                   (fr-(c->hz>3000?.83:.24)*fl+.016*hp)*(ne*(1.08+.29*noiseMix)+.068*friction*env)+env*turbulence;
        }
        // No access to this slot or any sample after the final publication.
        __atomic_store_n(&work->sungTo[part],slice+1,__ATOMIC_RELEASE);
    }
}

// The three producers own separate filter histories and separate slots.
// Once a slot is published it is read-only until the mixer releases it.
#ifdef _WIN32
static DWORD WINAPI singer(void *arg) {
#else
static void *singer(void *arg) {
#endif
    int part=(int)(uintptr_t)arg;
    static const unsigned short limits[]={VOICE_LIMITS};
    int point=0;
    for(int i=0;i<limits[part];i++)point+=voiceData[7*VCOUNT+i];
    voicePart(limits[part],limits[part+1],part,&point);
    return 0;
}

static void startSingers(void){
    for(int n=0;n<3;n++){
        void *arg=(void*)(uintptr_t)n;
#ifdef _WIN32
        HANDLE h=CreateThread(NULL,0,singer,arg,0,NULL);
        if(!h)ExitProcess(ERROR_NOT_ENOUGH_MEMORY);
        CloseHandle(h);
#else
        if(pthread_create(singers+n,NULL,singer,arg))abort();
#endif
    }
}

static double voiceLag(int i) { return i<0?0:wave[i]; }
