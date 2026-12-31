

// Draw the 450 by 300 gouache plate at the original 6x scale, then filter it.
// The high byte doubles as the even-odd crossing mask and the current stencil.
enum { PW=2700, PH=1800, STENCIL=0x01000000 };
typedef struct {float x,y;} PaintPoint;
static unsigned *paint;
static double paintSeed;

static double roll(void){
 // JavaScript rounds each multiply and add to binary64 before taking % 2**31.
 volatile double p=paintSeed*1103515245.;
 paintSeed=(long long)(p+12345.)&0x7fffffff;
 return paintSeed/2147483648.;
}
static double colNoise(double x){
 double t=sin(x*91.7)*43758.5;
 return t-floor(t);
}

static void crossing(PaintPoint a,PaintPoint b){
 if(a.y>b.y){PaintPoint tmp=a;a=b;b=tmp;}
 int y=(int)(a.y+.5f),end=(int)(b.y+.5f);
 if(y<0)y=0;
 if(y>=end)return;
 float dx=(b.x-a.x)/(b.y-a.y);
 for(;y<end&&y<PH;y++){
  int x=(int)(a.x+.5f+(y+.5f-a.y)*dx);
  if(x<0)x=0;
  if(x<PW)paint[PW*y+x]^=0x80000000;
 }
}
static void fillPaint(int x0,int y0,int w,int h,unsigned rgb){
 check(x0>=0 && y0>=0 && x0+w<=PW && y0+h<=PH);
 for(int y=y0;y<y0+h;y++){
  int inside=0;
  for(int x=x0;x<x0+w;x++){
   unsigned *p=paint+PW*y+x;
   inside^=*p>>31;
   *p=inside?rgb|STENCIL:*p&0xffffff;
  }
 }
}

static void bristles(int n,float alpha,float angle){
 while(n--){
  float x=roll()*PW,y=roll()*PH,a=angle+(roll()-.5)*.7,len=(8.+roll()*26)*6.;
  float dx=cos(a),dy=sin(a);
  int light=roll()<.5;
  unsigned c=light?0xbfe0ff:0x00040f;
  for(int m=0;m<6;m++){
   float o=(m-2.5)*(.5+roll()*.35)*6,s=roll()*len*.35,e=len*(.6+roll()*.4);
   float opacity=alpha*(.3+roll()*.7)*(light?.6:1)*256;
   float r=(.2+roll()*.45)*3;
   // Quadratic brush hairs. Work in stroke coordinates to round both ends.
   float left=x+dx*s-dy*o,span=dx*(e-s);
   for(int i=(int)(left-4);i<left+span+4;i++){
    if((unsigned)i>=PW)continue;
    float ix=i+.5f-x, base=y+(dy*ix+o)/dx;
    for(int j=(int)(base-4/dx);j<base+7/dx;j++){
     if((unsigned)j>=PH)continue;
     unsigned *v=paint+PW*j+i;
     if(!(*v&STENCIL))continue;
     float iy=j+.5f-y, pos=dx*ix+dy*iy;
     float excess=pos<s?pos-s:pos>e?pos-e:0;
     float t=(pos-excess-s)/(e-s);
     float d=dx*iy-dy*ix-o-9.6f*t*(1-t);
     float cov=r+.5f-sqrtf(d*d+excess*excess);
     if(cov<=0)continue;
     unsigned k=(unsigned)(opacity*(cov>1?1:cov)+.5f);
     unsigned rb=(*v&0xff00ff)*(256-k)+(c&0xff00ff)*k+0x800080;
     unsigned g=(*v&0xff00)*(256-k)+(c&0xff00)*k+0x8000;
     *v=STENCIL|((rb>>8)&0xff00ff)|((g>>8)&0xff00);
    }
   }
  }
 }
}

static void paintWindows(void){
 // x0, y0, x1, y1, then column and row spacing in tenths.
 static const short blocks[][6]={{27,52,68,178,37,76},{74,56,94,178,44,76},{144,62,207,180,41,74},{226,148,318,180,44,70}};
 for(int i=0;i<4;i++){
  const short *b=blocks[i];
  double dx=b[4]/10.,dy=b[5]/10.;
  for(double y=b[1];y<b[3];y+=dy){
   double lit=roll()<.42?b[0]+roll()*(b[2]-b[0])*.7:1e4;
   double end=lit+dx*(3+roll()*6);
   unsigned light=roll()<.55?0xe8a4b0:0xa6e0c6;
   int gap=3;
   for(double x=b[0],n=b[0];x<b[2];n+=3){
    double w=dx*(.42+.5*colNoise(n));
    unsigned c=x>=lit&&x<end?light:roll()<.12?0x0e2a5c:0x2a66b0;
    PaintPoint p[4];
    for(int j=0;j<4;j++){
     p[j].x=(x+((j==1||j==2)?w:0)+(roll()-.5)*.16)*6;
     p[j].y=(y+(j>=2?dy*.5:0)+(roll()-.5)*.16)*6;
    }
    for(int j=0;j<4;j++)crossing(p[j],p[(j+1)%4]);
    fillPaint((int)(x*6)-1,(int)(y*6)-1,(int)(w*6)+4,(int)(dy*3)+4,c);
    x+=w+dx*(.1+.22*colNoise(n+1));
    if(!gap--){
     x+=dx*(.35+.55*colNoise(n+2));
     gap=2+(int)(colNoise(n+.5)*4);
    }
   }
  }
 }
}

static const unsigned char *paintEnd;
static unsigned paintWord(const unsigned char **p){
 const unsigned char *b=*p;
 check(b<=paintEnd-2);
 *p+=2;
 unsigned short w; __builtin_memcpy(&w, b, 2); return w;
}

static PaintPoint midpoint(PaintPoint a,PaintPoint b){
 PaintPoint result;
 __asm__(
    "movq %1,%%xmm0\n\t"
    "movq %2,%%xmm1\n\t"
    "addps %%xmm1,%%xmm0\n\t"
    "movss %3,%%xmm1\n\t"
    "unpcklps %%xmm1,%%xmm1\n\t"
    "mulps %%xmm1,%%xmm0\n\t"
    "movq %%xmm0,%0"
    :"=r"(result):"r"(a),"r"(b),"m"(*(const float[]){.5f}):"xmm0","xmm1");
 return result;
}
static void outlines(const unsigned char **src){
 static PaintPoint points[2048];
 for(int n;(n=paintWord(src));){
  int x=paintWord(src),y=paintWord(src);
  check(n<2048 && paintEnd-*src>=n*2);
  n++;
  for(int i=0;i<n;i++){
   if(i){
    x+=(signed char)(*src)[0];
    y+=(signed char)(*src)[1];
    *src+=2;
   }
   points[i].x=(x+(roll()-.5)*.9)*6;
   points[i].y=(y+(roll()-.5)*.9)*6;
  }
  // Keep angular corners; connect the other midpoints with quadratic bends.
  PaintPoint p=points[n-1],a=midpoint(p,points[0]);
  for(int i=0;i<n;i++){
   PaintPoint q=points[i],r=points[(i+1)%n],b=midpoint(q,r);
   float u=q.x-p.x,v=q.y-p.y,w=r.x-q.x,z=r.y-q.y,dot=u*w+v*z;
   if(dot>0 && dot*dot>=.5184f*(u*u+v*v)*(w*w+z*z)){
    PaintPoint l=midpoint(a,q),h=midpoint(q,b),mid=midpoint(l,h);
    PaintPoint left=midpoint(midpoint(a,l),midpoint(l,mid));
    PaintPoint right=midpoint(midpoint(mid,h),midpoint(h,b));
    crossing(a,left);crossing(left,mid);crossing(mid,right);crossing(right,b);
   }else{crossing(a,q);crossing(q,b);}
   p=q;a=b;
  }
 }
}

static void skyline(void){
 static const unsigned colors[]={0x12326c,0x175088,0x155f94,0x1f7ca8,0x093684,0x1250a8};
 static const short stars[][3]={{20,70,7},{112,50,9},{122,104,5},{232,60,6},{262,48,10},{254,92,6},{288,112,5},{318,54,7},{336,96,5},{240,122,4}};
 paint=VirtualAlloc(NULL,PW*PH*sizeof *paint,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
 check(paint!=NULL);
 paintSeed=13*7919+13;
 float angle=.12f;
 const unsigned char *p=paths;
 paintEnd=p+sizeof paths;
 for(int i=0;i<PW*PH;i++)paint[i]=STENCIL|0x0830ac;
 bristles(420,.2f,angle);
 for(int i=0;i<10;i++){
  const short *s=stars[i];
  for(int y=-6;y<6;y++)for(int x=-6;x<6;x++)
   if((x+.5)*(x+.5)+(y+.5)*(y+.5)<.36*s[2]*s[2])
    paint[(s[1]*6+y)*PW+s[0]*6+x]=0xe4eeff;
 }
 for(int i=0;i<6;i++){
  if(i==1)paintWindows();
  outlines(&p);
  fillPaint(0,0,PW,PH,colors[i]);
  bristles(520,.26f,angle);
 }
 // Average 2x2 pixels in place, dropping the stencil byte.
 for(int y=0;y<PH;y+=2)for(int x=0;x<PW;x+=2){
  unsigned *v=paint+PW*y+x;
  unsigned g=(v[0]&0xff00)+(v[1]&0xff00)+(v[PW]&0xff00)+(v[PW+1]&0xff00)+0x200;
  unsigned rb=(v[0]&0xff00ff)+(v[1]&0xff00ff)+(v[PW]&0xff00ff)+(v[PW+1]&0xff00ff)+0x20002;
  paint[y*PW/4+x/2]=((rb>>2)&0xff00ff)|((g>>2)&0xff00);
 }
 update(&city,paint,PW/2);
 ID3D11DeviceContext_GenerateMips(ctx,city.view);
 VirtualFree(paint,0,MEM_RELEASE);
 paint=NULL;
}
