#include "breath.h"
// The thread drifting from the ember continues during the single exhale.
static void vapor(Matrix m,float t) {
    static float band[85][3];
    for (int j=0;j<=84;j++) {
        float f=j/84.f,v=4*t-14*f;
        float w=(.48f+.52f*sinf(v+.4f))*(.62f+.38f*cosf(v*1.8f));
        float x=f*(13+sinf(v*.61f)*11+sinf(v*1.02f)*5)+sinf(v)*1.5f*f;
        float y=-f*86;
        float r=.34f+f*3.4f*(.75f+.58f*sinf(v)+w*.41f);
        band[j][0]=x; band[j][1]=y;
        r*=clamp((1-f)/.24f);
        band[j][2]=r>.03f?r:.03f;
    }
    for (int layer=0;layer<2;layer++) {
        BeginPath(canvas);
        for (int j=0;j<170;j++) {
            float *p=band[j<=84?j:169-j];
            float o=(layer?(j<=84?-.95f:-.2f):(j<=84?-1:1))*p[2];
            vertex(m,p[0]+o,p[1]+o*.08f,!j);
        }
        CloseFigure(canvas);
        COLORREF tint=layer?RGB(130,154,187):RGB(70,91,138);
        finishPath(tint,0,0);
    }
}

static Matrix fromKey(Matrix base,const short *k) {
    // Every parent in the intro has zero rotation.
    float angle=k[2]/2048.f, scale=k[3]/1024.f;
    return (Matrix){base.x+base.u*(k[0]/8.f),base.y+base.u*(k[1]/8.f),
                    base.u*(scale*cosf(angle)),base.u*(scale*sinf(angle))};
}
static int cached[2];
static float lightData[2][4];
static void opening(int n) {
    int slot=n&1;
    if(cached[slot]==n)return;
    cached[slot]=n;
    PatBlt(canvas,0,0,rasterWidth,rasterHeight,BLACKNESS);
    Matrix root=fromKey((Matrix){0,0,2,0},bodyKeys[n]);
    const short *hand=pinchKeys[n];
    if(headKeys[n][3]){
        Matrix head=fromKey(root,headKeys[n]);
        celPaths(pocketPaths,root,ink,1);
        celPaths(pose,root,ink,1);
        celPaths(headPaths,head,ink,1);
    }
    Matrix fingers=fromKey(root,hand);
    if(hand[3])celPaths(gripPaths,fingers,ink,1);
    const short *k=stickKeys[n];
    float *light=lightData[slot];
    light[3]=k[4]/1024.f;
    if(k[3]){
        Matrix m=fromKey(root,k);
        celPaths(stickPaths,m,ink,1);
        light[0]=(m.x-30*m.u)*.5f;
        light[1]=(m.y-30*m.v)*.5f;
        light[2]=root.u*k[3]/2048.f;
    }
    if(hand[3])celPaths(indexPaths,fingers,ink,1);
    float t=n/8.f;
    if(smokeKeys[n][3])vapor(fromKey(root,smokeKeys[n]),t);
    k=breathKeys[n];
    if(k[3]) {
        preserveInk();
        exhale(fromKey(root,k),n-80);
    }
    upload(exposures+slot,(k[4]*165)>>10);
}
