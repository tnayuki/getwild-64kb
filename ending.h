// Second reel. Coordinates in the upper left 1920x1080 of the same DIB
// used for the opening. All exposure indices depend on song time, so seeking
// is deterministic even in shots with dozens of moving lights.
#include "late.h"
enum { INK=0x080c15, PAPER=0x141d2b, PALE=0x7a94b5, PINK=0xac93ae, LIGHT=0x6388b1 };
static COLORREF bgr(unsigned c) {
    return RGB(c>>16,c>>8,c);
}
static float ease(float x) {
    x=clamp(x);
    return x*x*(3-2*x);
}
static double fract(double x) { return x-floor(x); }
static double rnd(double n) { return fract(sin(n*127.1)*43758.5453); }
static float square(float x) { return x*x; }
static int tick(double b) { return (int)floor(b*40/11+.000001); }
static int step(double b) { return (tick(b)*11+4)/8; }
static int getShort(const unsigned char **src) {
    const unsigned char *p=*src;
    *src=p+2;
    return (short)lateWord(p);
}
static void rect(int x,int y,int w,int h,COLORREF c) {
    SetDCBrushColor(canvas,c);
    PatBlt(canvas,x,y,w,h,PATCOPY);
}
static void oval(int x,int y,int rx,int ry,COLORREF c) {
    SetDCBrushColor(canvas,c);
    Ellipse(canvas,x-rx,y-ry,x+rx,y+ry);
}
static void wash(unsigned c,float amount) {
    if (amount<=0) return;
    GdiFlush();
    for(int y=0;y<1080;y++) {
        unsigned *row=bits+rasterWidth*y;
        for(int x=0;x<1920;x++) row[x]=over(row[x],c,amount*256);
    }
}
// A radial fade across the edge of each light. fg is 0xRRGGBB like the DIB.
static void orb(float x,float y,float rx,float ry,unsigned fg,float alpha) {
    if (alpha<=0 || rx<.5f || ry<.5f) return;
    int left=x-1.08f*rx,top=y-1.08f*ry;
    if (left<0) left=0;
    if (top<0) top=0;
    for (int j=top;j<1080 && j<y+1.08f*ry;j++) {
        float edge=1.12f-square((j-y)/ry);
        unsigned *row=bits+j*rasterWidth;
        for (int i=left;i<1920 && i<x+1.08f*rx;i++) {
            float d=edge-square((i-x)/rx);
            float k=clamp(d*3.75f);
            // Smooth falloff around the butterfly, without concentric rings.
            if (fg==0xd2185c || (fg&0x1000000)) {
                float q=clamp(1-sqrtf(1.12f-d));
                k=q*q*q;
            }
            row[i]=over(row[i],fg,256*k*alpha);
        }
    }
}
static void dot(float x,float y,float r,unsigned color,float a) {
    orb(x,y,r,r,color,a);
}
// Place the flare on its own plane behind the cel. A broad bloom and a
// few thin, tapered rays change strength at different points in the pan.
static void flare(float x,float y,float r,unsigned color,float t,float alpha) {
    if(x-r*2.6f>=1920 || x+r*2.6f<=0 || alpha<=0)return;
    for(int j=0;j<3;j++) {
        float a=j==0?3.24f:j==1?.2f:-1.35f;
        float k=clamp(.44f+.64f*sinf(.714f*t+j*2.1f))*alpha;
        Matrix m={x,y,r*cosf(a),r*sinf(a)};
        BeginPath(canvas);
        vertex(m,.8f,-.046f,1);
        vertex(m,1.14f+k*(j?.64f:1.25f),0,0);
        vertex(m,.82f,.046f,0);
        CloseFigure(canvas);
        finishPath(bgr(over(PAPER,color,158*k)),0,0);
    }
    GdiFlush();
    dot(x,y,r*2.58f,color|0x1000000,.62f*alpha);
}
// Draw seeded background hatching as filled strips. A single outlined path
// containing hundreds of intersecting wide segments is very slow on Wine.
static void hatch(int x,int y,int w,int h,int n,float angle,int length,int seed,float width,COLORREF color) {
    float dx=cosf(angle),dy=sinf(angle);
    SetDCBrushColor(canvas,color);
    for (int i=0;i<n;i++) {
        float a=x+rnd(seed+i*1.7)*w, b=y+rnd(seed+i*2.3+40)*h;
        float l=length*(.4+.8*rnd(seed+i+80)), j=(rnd(seed+i+9)-.5)*.12;
        float r=width*(.25f+.2f*(i%3)), u=dx-dy*j, v=dy+dx*j;
        float c=a+u*l,d=b+v*l;
        u*=r;v*=r;
        POINT q[]={{a+v,b-u},{a-v,b+u},{c-v,d+u},{c+v,d-u}};
        Polygon(canvas,q,4);
    }
}
static void stage(int id,int ox,int oy) {
    const unsigned char *p=stageData+lateWord(stageData+2*id);
    while(*p) {
        int op=*p++;
        COLORREF c=RGB(p[0],p[1],p[2]);
        p+=3;
        if(op==3) {
            int width=*p++, n=getShort(&p);
            BeginPath(canvas);
            for (int j=0;j<n;j++) {
                int x=ox+getShort(&p), y=oy+getShort(&p);
                if (j) LineTo(canvas,x,y);
                else MoveToEx(canvas,x,y,NULL);
            }
            finishPath(width?0:c,c,width);
        } else {
            int x=ox+getShort(&p),y=oy+getShort(&p),w=getShort(&p),h=getShort(&p);
            if(op==1) rect(x,y,w,h,c);
            else if(op==2) oval(x,y,w,h,c);
            else {
                int n=getShort(&p),a=getShort(&p),l=getShort(&p),seed=getShort(&p);
                hatch(x,y,w,h,n,a*.001f,l,seed,getShort(&p)/16.f,c);
            }
        }
    }
}
static void stream(double b,int second) {
    int t=step(b),vx=second?1180:760, pink=!second && b>55.2 && b<58.4;
    if(second) wash(0x73566a,ease((b-117.2)/.5));
    for(int i=0;i<22;i++) {
        if(rnd(i*3+t)<.3) continue;
        float a=-3.14159265*(rnd(i+70)<.5?.02+.3*rnd(i+71):.98-.5*rnd(i+72));
        Matrix m={vx,640,cosf(a),sinf(a)};
        float l=1500+600*rnd(i),w=8+46*square(rnd(i+t*5)),k=26*(rnd(i+t*2)-.5);
        BeginPath(canvas);
        vertex(m,30+260*rnd(i+t),0,1);
        vertex(m,l/2,w*.5f+k,0);vertex(m,l,w,0);vertex(m,l,-w,0);vertex(m,l/2,k-w*.3f,0);
        CloseFigure(canvas);
        finishPath(bgr(pink&&i%4==0?PINK:i%3?LIGHT:PALE),bgr(INK),3);
    }
    GdiFlush();
    float depth[64]; int order[64];
    for (int i=0;i<64;i++) {
        int j=i;
        // Keep the ink on twos/threes, slide the light plane at film rate.
        depth[i]=fract(rnd(i+11)+b*(.09+.05*rnd(i+12)));
        while(j && depth[order[j-1]]>depth[i]) {order[j]=order[j-1];--j;}
        order[j]=i;
    }
    for (int j=0;j<64;j++) {
        int i=order[j];
        float z=depth[i],s=z*z*z*1.6f+.03f*z,side=rnd(i+21)<.5?-1:1;
        float x=vx+side*(120+1500*rnd(i+22))*s,hi=pow(rnd(i+23),2.2);
        float r=(40+210*pow(rnd(i+24),3))*s*(1+.05*sin(i+b*3))+6;
        int c=(pink||second)&&i%3==0?PINK:i%4?PALE:0x94a9c0;
        orb(x,640-.7f*r-hi*1000*s,r,r*.92f,c,.9f);
        if (hi<.3f) orb(x+side*r*.3f,666+420*s,r*1.5f,.17f*r+3,c,.8f);
    }
    if (second) wash(0xbaaab2,ease((b-118.1)/.8));
}
static void windshield(double b,int second) {
    if(!second && b<67.6) wash(PAPER,ease((b-66.9)/.7));
    double t=b+(second?40:0);
    GdiFlush();
    for(int i=0;i<12;i++) {
        float p=1-fract(rnd(i+200)+t*(.36+.28*rnd(i+2))),r=60+340*square(rnd(i+8));
        unsigned c=r>150?0x6b7f9e:0x615476;
        if(second) r*=1.1f;
        orb(2500-p*3100+(rnd(i+3)-.5)*700,-450+p*1950+(rnd(i+5)-.5)*900,r,r*(.8+.2*rnd(i)),c,.6f);
    }
    BeginPath(canvas);
    for(int i=0;i<18;i++) {
        float p=1-fract(rnd(i+300)+t*(.75+.5*rnd(i+4)));
        int x=2700-p*3300+(rnd(i+31)-.5)*1500,y=-500+p*2000+(rnd(i+32)-.5)*700;
        float l=200+700*rnd(i+33),w=4+20*square(rnd(i+34));
        MoveToEx(canvas,x,y,NULL);
        LineTo(canvas,x-l*.4+w,y+l*.34+w*.6);
        LineTo(canvas,x-l*.8,y+l*.62);
        LineTo(canvas,x-l*.45-w*.4,y+l*.3);
        CloseFigure(canvas);
    }
    finishPath(bgr(0x4f5870),0,0);
}
static void runner(double b,double l) {
    float z=ease((b-83.03)/2.02),v=ease((l-.18)/.315),open=.84f*v+.052f*z;
    float cam=pow(1.71,1-z),pitch=148*cam,out=1500*(1-v),a=-.16f+.18f*z;
    Matrix m={960,540,cosf(a),sinf(a)};
    rect(0,0,1920,1080,bgr(0x02758f));
    if(l>.29) lateCel(LC_SPRINT,960+238*z,564-28*z-528*cam*.48f,528*cam/465,tick(l-.29));
    BeginPath(canvas);
    for(int i=0;i<7;i++) {
        static const signed char sizes[]={20,-28,5,-18,38,-34,-2};
        float w=pitch*(1-open)*(1+sizes[i]*.0032f*open),y=(i-3)*pitch-w/2+43*cam;
        float top=y-(i?0:out),bottom=y+w+(i==6?out:0);
        vertex(m,-2600,top,1);vertex(m,2600,top,0);vertex(m,2600,bottom,0);vertex(m,-2600,bottom,0);
        CloseFigure(canvas);
    }
    finishPath(bgr(0x0f1c2d),0,0);
    if(z>0) lateCel(LC_FOREGROUND,7-(1-z)*1020,10,5,tick(l));
}
static void butterfly(int x,int y,float s,double b,int pose,float a) {
    if(a<=0 || y>1400) return;
    static const unsigned char flap[]={12,20,32,43,44,37,26,14,4,0,0,5};
    // The two original cubic outlines and their small lower lobes.
    static const signed char pts[][17][2]={
        {{0,0},{-14,-14},{-42,-48},{-47,-73},{-36,-67},{-8,-31},{2,-3},
         {0,0},{-7,-4},{-15,0},{-13,5},{-7,8},{-2,4},{1,1}},
        {{-1,0},{-3,-26},{5,-66},{20,-73},{38,-76},{43,-50},{38,-30},{35,-14},{17,-5},{1,0},
         {0,-1},{12,-7},{29,-5},{34,1},{26,7},{10,6},{0,3}},
    };
    static const unsigned char folds[][3]={{0,0,100},{3,4,99},{7,9,96},{14,16,91},{19,22,86},
        {12,23,79},{18,17,76},{24,15,73},{22,11,71},{18,7,68},{18,7,68}};
    int shine=pose<0;
    float f=pose>0?0:flap[tick(b)%12]*.01f;
    if(pose==10) f=.006f*flap[(tick(b)+2)%12];
    // A patch on the floor follows the opening of the wings. The tips
    // remain hinged to the same point throughout the reach.
    GdiFlush();
    if(shine) {
        dot(x,y-34*s,136*s,0xd2185c,a*(.37f+.36f*f));
    } else orb(x+9,y+5,s*(41-23*f),s*3.4f,0x0a101e,a*.69f);
    for(int i=0;i<2;i++) {
        float ang=shine?-.16f+(i?.93f:.26f)*f:folds[pose][i]*.01f+(i?.57f:.26f)*f;
        float w=shine?1.17f*(1-(i?.24f:.67f)*f):(i?1.13f-.34f*f:1-.31f*f);
        float h=shine?.83f:i?folds[pose][2]*.01f:1;
        float u=s*cosf(ang),v=s*sinf(ang);
        int n=i?10:7;
        POINT p[17];
        BeginPath(canvas);
        for(int j=0;j<n+7;j++) {
            float a=pts[i][j][0]*w,b=pts[i][j][1]*h;
            p[j]=(POINT){x+u*a-v*b+.5f,y+u*b+v*a+.5f};
        }
        PolyBezier(canvas,p,n);
        CloseFigure(canvas);
        PolyBezier(canvas,p+n,7);
        CloseFigure(canvas);
        unsigned pale=i?0xbd8da8:0x9d678b,hot=i?0xca1067:0xa00553;
        unsigned color=pose<0?hot:pale;
        finishPath(bgr(over(0x1a2637,color,a*256)),0,0);
        // Two pieces of light share the wing's foreshortening and hinge.
        Matrix m={x,y,u,v};
        BeginPath(canvas);
        vertex(m,(i?7:-13)*w,-25*h,1);
        vertex(m,(i?14:-39)*w,-62*h,0);
        vertex(m,(i?23:-44)*w,-70*h,0);
        vertex(m,(i?32:-40)*w,-67*h,0);
        vertex(m,(i?17:-27)*w,-45*h,0);
        CloseFigure(canvas);
        finishPath(bgr(over(0x1a2637,over(color,0xffc0cf,75+120*f),a*256)),0,0);
    }
}
static void roof(double b) {
    float k=1-ease((b-178)/5.7),z=1+.4f*k,px=ease((b-186.6)/6.6)*1130,gy=740+397*k;
    int t=step(b);
    double time=t*.2,lightning=b-(b>180?184.1:174.9);
    if(lightning>=0 && lightning<.8 && t%3!=1) {
        int x=b>180?1330:640,y=-10;
        BeginPath(canvas);
        MoveToEx(canvas,x,y,NULL);
        for(int i=0;i<9;i++) {
            x+=(rnd(i+t)-.55)*80;y+=26+40*rnd(i+4);
            LineTo(canvas,x,y);
        }
        finishPath(0,bgr(0x1c74e6),5);
    }
    GdiFlush();
    static const short moon[][5]={
        {1331,454,133,1,1765},{815,499,84,0,1747},{1111,674,97,0,1789},{1063,562,45,0,0},
        {1563,529,42,0,0},{1186,656,57,1,1746},{577,665,14,0,0},{1379,595,36,2,0},
        {863,608,23,2,0},{504,683,8,0,0},{755,698,15,0,0},{1126,505,11,0,0}
    };
    for(int i=0;i<12;i++) {
        const short *p=moon[i];
        float x=815-410*k+(p[0]-815)*z+px,y=499+301*k+(p[1]-499)*z,r=p[2]*z;
        unsigned color=p[3]==1?0x85a1c7:p[3]?0x2099a7:0xb39fbc;
        float a=1;
        if(p[4] && time>=p[4]*.1) {
            float q=fract((time-p[4]*.1)/8.8)*4,e=i==5?2.85f:1.8f;
            a=q<e?clamp(1-q/.7f):ease((q-e)/.7f);
            if(i<3 && q<1.6f) {
                static const signed char shifts[3][2]={{-10,-9},{5,11},{14,2}};
                dot(x,y,r,color,clamp(q/.15f)*clamp((1.6f-q)/.7f));
                dot(x+r*shifts[i][0]/100,y+r*shifts[i][1]/100,r,PAPER,1);
            }
        } else if(i==2) a=ease((time-174.2)/1.5);
        if(!i) flare(x,y,r,color,b,a);
        dot(x,y,r,color,a);
    }
    stage(15,px,gy-740);
    if(px>5) {
        float x=px-708;
        lateCel(LC_ROOF,x,gy-663,3.55f,tick(b+12));
        static const short q[5][3]={{1090,54,10},{1170,61,14},{1250,97,36},{1310,57,6},{1361,47,13}};
        GdiFlush();
        for(int i=0;i<5;i++) dot(x+q[i][0],gy-q[i][1],q[i][2],PINK,ease((b-191)/1.8));
    }
}
static void paintDrawing(int id,double b,double l) {
    rect(0,0,1920,1080,bgr(PAPER));
    if(id!=2 && id!=8 && id!=15) stage(id,0,0);
    markTime(1);
    switch(id) {
    case 0: case 7: stream(b,id==7); break;
    case 1: case 6: {
        if(id==6) stage(1,0,0);
        float z=1+.096f*ease((b-103)/11);
        if(id==6 || b<67.6) lateCel(LC_FACE,970-720*z,533-540*z,3*z,0);
        break;
    }
    case 2: {
        int p=(1-ease((b-72.6)/3.3))*1420;
        stage(2,-p,0);
        static const short lamps[][3]={{2540,330,150},{2980,520,84},{2650,760,70}};
        GdiFlush();
        for(int i=0;i<3;i++){
            float x=lamps[i][0]-p,y=lamps[i][1],r=lamps[i][2];
            unsigned color=i?PALE:PINK;
            float on=clamp(1.25-1.1*fabs(fract((b-68)*.16+i*.33)-.5));
            if(!i) flare(x,y,r,color,b,on);
            dot(x,y,r,color,on);
        }
        lateCel(LC_BACK,-p,0,1,0);
        if(p>40 && p<1380) hatch(-300,0,2200,1080,60,0,700,step(b)*13,4,bgr(0x0b111c));
        break;
    }
    case 3: lateCel(LC_BENCH,920,8,3.6f,0);lateCel(LC_CAN,1440,573,.86f,0);break;
    case 4: lateCel(LC_GLINTS,59,-2,4,0);break;
    case 5: runner(b,l);break;
    case 8: {
        int sc=62+ease((b-128.2)/6.6)*1728,y=773+sc;
        stage(8,0,sc-62);
        float f=tick(l)/8.f, fade=ease((l-3.98)/1.38);
        GdiFlush();
        if (fade<1) {
            int cy=-114+(y+114)*clamp(f/1.08f);
            int saved=SaveDC(canvas);
            // The base of the light follows the curved floor contact line.
            BeginPath(canvas);
            MoveToEx(canvas,207,-400,NULL);
            for(int i=-14;i<=14;i++) LineTo(canvas,445+17*i,y+2.5f-.1f*i*i);
            LineTo(canvas,683,-400);
            EndPath(canvas);
            SelectClipPath(canvas,RGN_AND);
            oval(445,cy,234,234*(1-.052f*ease((f-.93f)/.23f)),bgr(over(PAPER,0x8287aa,187*(1-fade))));
            RestoreDC(canvas,saved);
        }
        butterfly(453,y-26,1.085f,b,-1,ease((l-4.01)/1.1));
        lateCel(LC_WALL,317+sc*.015f,sc-1790,2.78f,0);
        break;
    }
    case 9: lateCel(LC_LEAP,603,405,1.8f,0);break;
    case 10: {
        int n=1+tick(b-142.1);
        if(n<0)n=0;
        if(n>10)n=10;
        const unsigned char *p=shadowData+8*n;
        int w=lateWord(p+4)/2;
        oval(905,398,325,65,bgr(0x080f1a));
        oval(lateWord(p)+w,lateWord(p+2),w,lateWord(p+6),bgr(0x0b1522));
        lateCel(LC_REACH,0,0,2.5f,n);
        // Keep both wings intact until the last hint of pink fades.
        butterfly(461,804,2.47f,b,n,1-ease((b-145.88)/.82));
        break;
    }
    case 11: lateCel(LC_OVERHEAD,230,0,2.76f,0);break;
    case 12: lateCel(LC_STAIRS,318,331,2.74f,tick(l));break;
    case 13: {
        int f=(int)(l*120/11+1e-5);
        lateCel(LC_LOOKUP,0,0,6,f<6?f/2:1+f/3);
        wash(0xb08c96,.94f*ease((b-171)/.55));break;
    }
    case 14: lateCel(LC_PASSAGE,807,339,.9f,0);break;
    case 15: roof(b);break;
    }
}

// Keep the last held drawing in the DIB space used for smoke during
// the opening. Live camera moves bypass the cache. The glass, captions
// and film gate are separate exposures even during a long hold.
static int heldDrawing;
static void ending(double b) {
    static const short cuts[]={520,616,688,776,792,804,976,1152,1196,1372,1388,1488,1512,1688,1716,1736,3000};
    int id=0;
    while (b*10>=cuts[id+1]) ++id;
    double l=b-cuts[id]/10.;
    int key=0;
    switch(id) {
    case 1: key=b<67.6?1:2; break;
    case 6: key=b<=103?6:b>=114?7:0; break;
    case 5:
        if(b>=85.05) key=256+tick(l)*64+tick(l-.29);
        break;
    case 12: key=128+tick(l); break;
    case 3: case 4: case 9: case 11: case 14: key=id; break;
    }
    unsigned *saved=bits+CEL_PIXELS;
    const unsigned length=1080*3840*sizeof(*bits);
    if(key && heldDrawing==key) {
        markTime(1);
        memcpy(bits,saved,length);
    } else {
        paintDrawing(id,b,l);
        if(key) {
            GdiFlush();
            memcpy(saved,bits,length);
        }
        heldDrawing=key;
    }
    if(id==1 || id==6) windshield(b,id==6);
    if(id==12) {
        GdiFlush();
        for(int j=0;j<5;j++) {
            float p=fract(rnd(j+120)+b*(.42+.25*rnd(j+121)));
            if(p>.1f && p<.91f) dot(920+p*340,142-p*40,13+18*rnd(j+122),PALE,.95f);
        }
    }
}
