// Vector cels for the second half. Include after figure.h.
// artwork.inc provides the cel data.

enum {
    LC_FACE, LC_BACK, LC_BENCH, LC_CAN, LC_GLINTS, LC_SPRINT,
    LC_FOREGROUND, LC_WALL, LC_LEAP, LC_REACH, LC_OVERHEAD,
    LC_STAIRS, LC_LOOKUP, LC_PASSAGE, LC_ROOF
};

static int lateWord(const unsigned char *p) {
    unsigned short w; __builtin_memcpy(&w, p, 2); return w;
}

static int lateDelta(const unsigned char **src) {
    const unsigned char *p=*src;
    int v=*p++;
    if (v==5) {
        v=(short)lateWord(p);
        *src=p+2;
        return v;
    }
    *src=p;
    return v-128;
}

// Coefficients are per limb and stay in its local drawing coordinates.
// Bytes 6 and 7 move the roof coat and the trailing hem by different amounts.
static void lateGroup(const unsigned char *p,const unsigned char *affine,
                      Matrix m,int frame,int flip,const COLORREF *pal,COLORREF rim,
                      int id,float motion) {
    typedef float LatePoint __attribute__((vector_size(8)));
    LatePoint tr[3];
    for (int i=0;i<3;i++) {
        float x=(short)lateWord(affine+4*i);
        float y=(short)lateWord(affine+4*i+2);
        tr[i]=(LatePoint){flip?-x:x,y}*(i<2?1.f/2048:1.f/8);
    }
    float weight=sqrtf(fabsf(tr[0][0]*tr[1][1]-tr[0][1]*tr[1][0]))*fabsf(m.u)/8.f;
    int x=0,y=0;
    while (*p) {
        int style=*p++;
        int width=style>>4?(int)(*p++*weight+.5f):0;
        int outside=-1;
        LatePoint a[4]={{0}};
        COLORREF fill=pal[style&15], pen=pal[style>>4];
        if (!fill && !width) width=1;
        check(BeginPath(canvas));
        while (*p) {
            // 1 move, 2 quadratic, 3 cubic, 4 close. A bare delta is a line.
            int op=*p<=4?*p++:0;
            if (op==4) { CloseFigure(canvas); continue; }
            int degree=op<2?1:op;
            for (int j=1;j<=degree;j++) {
                int off=0;
                if (*p==6||*p==7) {
                    off=(signed char)lateData[(frame+(*p++==7?13:0))&15];
                }
                x+=lateDelta(&p); y+=lateDelta(&p);
                a[j]=tr[0]*(float)x+tr[1]*(float)(y+off)+tr[2];
                // Work on the cel's Bezier controls before stroking and
                // filling. The roots of the hair and the elbows stay fixed.
                float px=a[j][0],py=a[j][1];
                if(id==LC_FOREGROUND) {
                    float lock=clamp((px-91)/52)*clamp((py-70)/121);
                    a[j][0]+=motion*lock;
                    a[j][1]-=.33f*motion*lock;
                } else if(id==LC_ROOF || id==LC_STAIRS) {
                    float lift=motion*clamp((91-py)/65)*clamp((85-fabsf(px))/48);
                    a[j][1]-=lift;
                    a[j][0]+=.42f*lift*clamp((55-py)/33);
                }
                // The outer matrix in lateCel has translation and scale only.
                // A Bezier stays inside its control hull. Skip the fill/stroke
                // only if all points lie beyond the same edge, allowing for ink.
                int edge=width+2;
                float screenY=m.y+m.u*a[j][1];
                int mask=(screenY < -edge) | ((screenY > 1080+edge)<<1);
                outside &= mask;
            }
            if (degree>1) {
                for (int k=1;k<8;k++) {
                    float u=k*.125f,v=1-u;
                    LatePoint point=a[0]*v*v+a[1]*(2*u*v)+a[2]*u*u;
                    if(degree==3)point=point*v+u*(a[1]*v*v+a[2]*(2*u*v)+a[3]*u*u);
                    vertex(m,point[0],point[1],0);
                }
            }
            a[0]=a[degree];
            vertex(m,a[0][0],a[0][1],op==1);
        }
        ++p;
        // Keep the arm free of both the ink stroke and the offset glint.
        if (outside || (rim && (style&15)>=12)) check(EndPath(canvas));
        else finishPath(fill&&rim?rim:fill,rim?rim:pen,width);
    }
}

// x,y,s are figure() coordinates on the 1920 x 1080 artboard. frame is
// sprint exposure modulo six, hand 0..10, lookup 0..9, roof exposure modulo 16.
static void lateCel(int id,float x,float y,float s,int frame) {
    static const COLORREF inks[3][15]={
        {0,RGB(7,14,24),RGB(16,25,42),RGB(30,48,70),RGB(52,80,109),RGB(100,133,169),
         RGB(134,166,204),RGB(11,19,35),RGB(8,14,27),RGB(157,82,110),RGB(42,66,96),RGB(48,74,104),
         RGB(53,80,109),RGB(28,46,69),RGB(69,97,127)},
        {0,RGB(8,14,24),RGB(13,21,36),RGB(20,31,47),RGB(26,40,59),RGB(33,51,74),
         RGB(123,153,187),RGB(11,19,35),RGB(8,14,27)},
        {0,RGB(12,22,35),RGB(22,37,55),RGB(30,48,69),RGB(35,56,79),RGB(47,70,95),
         RGB(113,143,181),RGB(65,95,126),0,0,0,0,RGB(39,62,87),RGB(24,40,59),RGB(56,82,108)}
    };
    if (frame<0) frame=0;
    int flip=id==LC_SPRINT && frame%6>=3;
    int poseIndex=id==LC_SPRINT?frame%3:
                  id==LC_REACH?(frame>10?10:frame):
                  id==LC_LOOKUP?(frame>9?9:frame):0;
    const unsigned char *index=lateData+16+3*id;
    int style=index[2];
    float motion=id==LC_FOREGROUND?
        ((signed char)lateData[frame&15]+(signed char)lateData[(frame+13)&15])*.34f:
        1.75f*sinf(frame*.215f)+.4f*sinf(frame*.39f);
    const COLORREF *pal=inks[style==4?2:!(style&1)];
    const unsigned char *parts=lateData+lateWord(lateData+lateWord(index)+2*poseIndex);
    // One-pixel rim behind the figure. Sprinter swaps the two sides of its stride.
    for (int shadow=1;shadow>=0;--shadow) {
        COLORREF rim=shadow?(style==2?RGB(17,27,42):RGB(111,146,177)):0;
        Matrix m={x+(shadow && style<2?3:0),y-shadow,s,0};
        for (const unsigned char *p=parts;lateWord(p);p+=4) {
            lateGroup(lateData+lateWord(p+2),lateData+lateWord(p),m,frame,flip,pal,rim,id,motion);
        }
    }
}
