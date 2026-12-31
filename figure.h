// Draw the supplied cels with round joins and eight subpixels per design unit.
// A shared rasterizer handles both the resting pose and the animated gesture.

typedef struct { float x,y,u,v; } Matrix;
static HDC canvas;
static unsigned *bits;
static HBITMAP bitmap;
static int rasterWidth,rasterHeight;
static void newCanvas(HDC dc, int width,int height) {
    BITMAPINFO info = {.bmiHeader = {
        .biSize = sizeof(BITMAPINFOHEADER), .biWidth = width, .biHeight = -height,
        .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB }};
    rasterWidth=width; rasterHeight=height;
    canvas=CreateCompatibleDC(dc);
    bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    check(canvas && bitmap);
    SelectObject(canvas,bitmap);
    SelectObject(canvas,GetStockObject(DC_BRUSH));
    SelectObject(canvas,GetStockObject(NULL_PEN));
    SetPolyFillMode(canvas,WINDING);
}
static void vertex(Matrix m,float x,float y,int move) {
    int a=(int)(m.x+m.u*x-m.v*y+.5f), b=(int)(m.y+m.v*x+m.u*y+.5f);
    if (move) MoveToEx(canvas,a,b,NULL);
    else LineTo(canvas,a,b);
}
static void finishPath(COLORREF fill,COLORREF stroke,int width) {
    check(EndPath(canvas));
    if (fill) SetDCBrushColor(canvas,fill);
    if (!width) { check(FillPath(canvas)); return; }
    LOGBRUSH brush={BS_SOLID,stroke,0};
    HPEN pen=ExtCreatePen(PS_GEOMETRIC|PS_SOLID|PS_ENDCAP_ROUND|PS_JOIN_ROUND,width,&brush,0,NULL);
    check(pen!=NULL);
    HGDIOBJ prev=SelectObject(canvas,pen);
    check(fill?StrokeAndFillPath(canvas):StrokePath(canvas));
    SelectObject(canvas,prev);
    DeleteObject(pen);
}
static const COLORREF ink[]={0,RGB(3,5,15),RGB(13,22,48),RGB(7,10,20),
        RGB(1,2,6),RGB(203,42,22),RGB(255,107,36),RGB(255,204,80)};
static const COLORREF mask[]={0,RGB(255,0,0),RGB(255,255,0)};
static void celPaths(const unsigned char *p,Matrix m,const COLORREF *colors,float length) {
    float factor=sqrtf(m.u*m.u+m.v*m.v)/8;
    int px=0,py=0,sx=0,sy=0;
    while (*p) {
        int style=*p++, width=*p++, count=p[0]|(p[1]<<8);
        p+=2;
        BeginPath(canvas);
        for (int i=0;i<count;i++) {
            int u=p[0]+256*p[1],v=p[2]+256*p[3];
            p+=4;
            int x1=px+sx+((u>>1)^-(u&1));
            int y1=py+sy+(((v&32767)>>1)^-(v&1));
            sx=x1-px; sy=y1-py; px=x1; py=y1;
            if(v&0x8000) sx=sy=0;
            float x=px/8.f-128,y=py/8.f-16;
            vertex(m,x,y*length,v&0x8000);
        }
        COLORREF fill=colors[style&15], stroke=colors[style>>4];
        finishPath(fill,stroke,(int)(width*factor+.5f));
    }
}
static unsigned over(unsigned d,unsigned s,unsigned a) {
    // One 16-bit lane per channel, d + (s-d)*a/256.
    unsigned out;
    __asm__(
       "movd %1,%%xmm0\n\t"
       "movd %2,%%xmm1\n\t"
       "movd %3,%%xmm2\n\t"
       "pxor %%xmm3,%%xmm3\n\t"
       "punpcklbw %%xmm3,%%xmm0\n\t"
       "punpcklbw %%xmm3,%%xmm1\n\t"
       "psubw %%xmm0,%%xmm1\n\t"
       "pshuflw $0,%%xmm2,%%xmm2\n\t"
       "pmullw %%xmm2,%%xmm1\n\t"
       "psllw $8,%%xmm0\n\t"
       "paddw %%xmm1,%%xmm0\n\t"
       "psrlw $8,%%xmm0\n\t"
       "packuswb %%xmm3,%%xmm0\n\t"
       "movd %%xmm0,%0"
       :"=r"(out):"rm"(d),"rm"(s),"rm"(a):"xmm0","xmm1","xmm2","xmm3");
    return out & 0xffffff;
}
// Keep the silhouette under the translucent exhale. Without this step
// the city would show through the actor wherever the smoke crosses him.
enum { CEL_PIXELS=16*WIDTH*HEIGHT };
static void preserveInk(void) {
    GdiFlush();
    memcpy(bits+CEL_PIXELS,bits,CEL_PIXELS*sizeof *bits);
}
static unsigned premultiply(const unsigned *pixel,unsigned mist) {
    unsigned color=*pixel&0xffffff;
    if (!color) return 0;
    if (color==0x465b8a || color==0x829abb) mist=156;
    else if (color==0x7388a9 || color==0xc5d2df) {
        unsigned under=pixel[CEL_PIXELS]&0xffffff;
        if (under) return over(under,color,mist)|0xff000000;
    } else return color|0xff000000;
    return (mist<<24)|over(0,color,mist);
}
static void upload(Plate *target,int alpha) {
    GdiFlush();
    int w=rasterWidth; unsigned *out=bits;
    // The output cursor trails both input rows in the same DIB.
    for (int y=0;y<rasterHeight;y+=2) for (unsigned *v=bits+w*y,*end=v+w;v<end;v+=2) {
        unsigned a=v[0],b=v[1],c=v[w],d=v[w+1];
        if (alpha>=0) {
            if (a==b && a==c && a==d) {
                *out++=premultiply(v,alpha);
                continue;
            }
            a=premultiply(v,alpha); b=premultiply(v+1,alpha);
            c=premultiply(v+w,alpha); d=premultiply(v+w+1,alpha);
        }
        // Round a 2x2 box average once in each lane, including alpha.
        unsigned sum;
        __asm__(
           "pxor %%xmm4,%%xmm4\n\t"
           "movd %1,%%xmm0\n\t"
           "movd %2,%%xmm1\n\t"
           "movd %3,%%xmm2\n\t"
           "movd %4,%%xmm3\n\t"
           "punpcklbw %%xmm4,%%xmm0\n\t"
           "punpcklbw %%xmm4,%%xmm1\n\t"
           "punpcklbw %%xmm4,%%xmm2\n\t"
           "punpcklbw %%xmm4,%%xmm3\n\t"
           "paddw %%xmm1,%%xmm0\n\t"
           "paddw %%xmm3,%%xmm2\n\t"
           "paddw %%xmm2,%%xmm0\n\t"
           "psrlw $1,%%xmm0\n\t"
           "pavgw %%xmm4,%%xmm0\n\t"
           "packuswb %%xmm4,%%xmm0\n\t"
           "movd %%xmm0,%0"
           :"=r"(sum):"rm"(a),"rm"(b),"rm"(c),"rm"(d):
             "xmm0","xmm1","xmm2","xmm3","xmm4");
        *out++=sum;
    }
    update(target,bits,w/2);
}
static void figure(HDC dc) {
    newCanvas(dc,2048,4096);
    Matrix m={1024,128,8,0};
    celPaths(pocketPaths,m,mask,1);
    celPaths(pose,m,mask,1);
    celPaths(headPaths,m,mask,1);
    upload(&cel,-1);
    DeleteDC(canvas); DeleteObject(bitmap);
}
