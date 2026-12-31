#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include "artwork.h"

enum { WIDTH=960, HEIGHT=540, FPS=24, BEATS=MIDI_TICKS/MIDI_TPQ, FRAME_COUNT=(BEATS*5*FPS+5)/11 };
enum { CONTACT_FRAME=(160*FPS+5)/11, supersample=1 };
static const double period = BEATS*5./11.;
static const char title[]="GET WILD 64KB";
static int background,once,viewWidth,viewHeight;

enum {testing=0,movie=0,streaming=0,roofPlate=0};
static void failBrief(void) {
    if (!once) MessageBoxA(NULL,"Unable to start Direct3D 11.",title,MB_ICONERROR);
    ExitProcess(2);
}
#define check(ok) do { if (!(ok)) failBrief(); } while (0)
#define dx(expr) check(SUCCEEDED(expr))

typedef struct { ID3D11Texture2D *image; ID3D11ShaderResourceView *view; } Plate;
typedef struct { float x,y,z,w; } Vec;
static ID3D11Device *gpu;
static ID3D11DeviceContext *ctx;
static IDXGISwapChain *chain;
static ID3D11RenderTargetView *display,*firstPass;
static ID3D11PixelShader *scene,*tape;
static ID3D11Buffer *params;
static ID3D11Texture2D *back;
static Plate city,cel,screen,exposures[2];
static Vec uniforms[6];
static int outputWidth,outputHeight;

static void texture(Plate *p,int w,int h,int mip) {
    D3D11_TEXTURE2D_DESC d={.Width=w,.Height=h,.MipLevels=!mip,.ArraySize=1,
        .Format=DXGI_FORMAT_B8G8R8A8_UNORM,.SampleDesc={1,0},
        .BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,
        .MiscFlags=mip?D3D11_RESOURCE_MISC_GENERATE_MIPS:0};
    dx(ID3D11Device_CreateTexture2D(gpu,&d,NULL,&p->image));
    dx(ID3D11Device_CreateShaderResourceView(gpu,(ID3D11Resource*)p->image,NULL,&p->view));
}
static void update(Plate *p,unsigned *src,int pitch) {
    ID3D11DeviceContext_UpdateSubresource(ctx,(ID3D11Resource*)p->image,0,NULL,src,pitch*4,0);
}
static void shader(const char *src,int vertex,void *out) {
    ID3DBlob *code,*msg=NULL;
    HRESULT hr=D3DCompile(src,lstrlenA(src),NULL,NULL,NULL,vertex?"VS":"PS",
                       vertex?"vs_5_0":"ps_5_0",0,0,&code,&msg);
    if (msg) ID3D10Blob_Release(msg);
    dx(hr);
    void *data=ID3D10Blob_GetBufferPointer(code);
    SIZE_T size=ID3D10Blob_GetBufferSize(code);
    dx(vertex?ID3D11Device_CreateVertexShader(gpu,data,size,NULL,out):
              ID3D11Device_CreatePixelShader(gpu,data,size,NULL,out));
    ID3D10Blob_Release(code);
}
static void pass(ID3D11RenderTargetView *target,ID3D11PixelShader *shader,
                 D3D11_VIEWPORT *area,Plate *src) {
    ID3D11DeviceContext_OMSetRenderTargets(ctx,1,&target,NULL);
    ID3D11DeviceContext_PSSetShaderResources(ctx,0,1,&src->view);
    ID3D11DeviceContext_UpdateSubresource(ctx,(ID3D11Resource*)params,0,NULL,uniforms,0,0);
    ID3D11DeviceContext_PSSetShader(ctx,shader,NULL,0);
    ID3D11DeviceContext_RSSetViewports(ctx,1,area);
    ID3D11DeviceContext_Draw(ctx,3,0);
}
#include "skyline.h"
#include "figure.h"
#include "sound.h"

// The worker publishes the art and PCM without touching the immediate context.
static DWORD WINAPI prepareShow(void *unused) {
    (void)unused;
    check(unpackArtwork());
    publish(ART_READY);
    synthesize(-1);
    publish(INTRO_READY);
    synthesize(INTRO_BLOCKS);
    publish(ALL_READY);
    return 0;
}

static void setup(HWND win,HDC dc) {
    // Render at film resolution. DXGI scales the result to the client area.
    outputWidth=testing?WIDTH:1920;
    outputHeight=testing?HEIGHT:1080;
    DXGI_SWAP_CHAIN_DESC d={.BufferDesc={.Width=outputWidth,.Height=outputHeight,
                .Format=DXGI_FORMAT_B8G8R8A8_UNORM},.SampleDesc={1,0},
                .BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT,.BufferCount=1,
                .OutputWindow=win,.Windowed=TRUE};
    static const GUID imageClass={0x6f15aaf2,0xd208,0x4e89,{0x9a,0xb4,0x48,0x95,0x35,0xd3,0x4f,0x9c}};
    static const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
    dx(D3D11CreateDeviceAndSwapChain(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,0,&level,1,
                                   D3D11_SDK_VERSION,&d,&chain,&gpu,NULL,&ctx));
    dx(IDXGISwapChain_GetBuffer(chain,0,&imageClass,(void**)&back));
    dx(ID3D11Device_CreateRenderTargetView(gpu,(ID3D11Resource*)back,NULL,&display));
    awaitStage(ART_READY);
    ID3D11VertexShader *vs;
    shader(sceneSource,1,&vs);
    shader(sceneSource,0,&scene);
    shader(tapeSource,0,&tape);
    ID3D11DeviceContext_VSSetShader(ctx,vs,NULL,0);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    static const D3D11_BUFFER_DESC buffer={.ByteWidth=sizeof uniforms,.BindFlags=D3D11_BIND_CONSTANT_BUFFER};
    dx(ID3D11Device_CreateBuffer(gpu,&buffer,NULL,&params));
    ID3D11DeviceContext_PSSetConstantBuffers(ctx,0,1,&params);
    static const D3D11_SAMPLER_DESC desc={.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR,
        .AddressU=D3D11_TEXTURE_ADDRESS_CLAMP,.AddressV=D3D11_TEXTURE_ADDRESS_CLAMP,
        .AddressW=D3D11_TEXTURE_ADDRESS_CLAMP,.MaxAnisotropy=1,
        .ComparisonFunc=D3D11_COMPARISON_NEVER,.MaxLOD=16};
    ID3D11SamplerState *sampler;
    dx(ID3D11Device_CreateSamplerState(gpu,&desc,&sampler));
    ID3D11DeviceContext_PSSetSamplers(ctx,0,1,&sampler);
    texture(&city,PW/2,PH/2,1);
    skyline();
    texture(&cel,1024,2048,0);
    figure(dc);
    newCanvas(dc,4*WIDTH,8*HEIGHT);
    rasterHeight=4*HEIGHT;
    for(int i=0;i<2;i++) texture(exposures+i,1920,1080,0);
    texture(&screen,1920,1080,0);
    dx(ID3D11Device_CreateRenderTargetView(gpu,(ID3D11Resource*)screen.image,NULL,&firstPass));
    uniforms[4].x=-1;
}

static float clamp(float x) { return x<0?0:x>1?1:x; }
#include "opening.h"
static void walk(double seconds,int n) {
    double b=seconds*2.2-12;
    float t=clamp((b-36)/15.5);
    t=t*t*(3-2*t);
    // Snap the contact and all four half-beat accents to the nearest
    // photographed frame. Give the last accent two overshoot drawings.
    double strike=b-34+1.1/FPS;
    int step=strike<0?-1:(int)(4*strike);
    static const unsigned char sizes[]={6,17,31,41,55,65,115,109,103};
    float grow=step<0?0:step<9?sizes[step]*.01f:1;
    float light=step<0?0:.42f+.58f*grow;
    float scale=5.46*pow(2.67/5.46,t);
    float y=17;
    // Constant slots hold the pose, ember and zoom in that order.
    float zoom=1.42f-.42f*t;
    if(n>=0){
        const float *p=lightData[n&1];
        uniforms[1]=(Vec){p[0],p[1],p[2],p[3]};
        scale=n>=98?-3:n>=18?-2:-1;
        // A fractional cel number drives both camera planes. Only the
        // drawing, ember and smoke clock use the integral exposure n.
        y=seconds*8;
        zoom=n>=98?1.58f-.48f*clamp((y-98)/18):n>=18?1.86f+.19f*clamp((y-18)/61):1.10f+.1f*y/18;
        b=n*11./40-12;
    } else {
        // The wide end of the toss lines up with the first spark. Hold the
        // figure on its own plane while the camera moves into the smoke.
        float track=clamp((b-20)/2.6);
        zoom-=.32f*(1-track*track*(3-2*track));
        float hit=floor((b-20+1.1/FPS)*40/11)*.125f;
        uniforms[1]=(Vec){hit,light,0,0};
    }
    uniforms[2]=(Vec){zoom,step>=0?15.45f:floor(b*40/11+1e-6)/8,
                step<0?-1:3*grow,strike>=0&&strike<.18?.76f:0};
    uniforms[0]=(Vec){background?0:scale,y,-(4+9*light)*(1-.4f*t),n>=0?-1:2+4*light};
}
#define markTime(n) ((void)0)
#include "ending.h"
#include "verse.h"
#include "film.h"
#include "captions.h"
static void sendDib(Plate *dst,double beat) {
    subtitles(beat);
    GdiFlush();
    markTime(3);
    update(dst,bits,rasterWidth);
    markTime(4);
}
static void draw(double seconds) {
    double beat=seconds*2.2,shot=beat-12;
    unsigned filmFrame=(unsigned)(seconds*FPS+.5);
    if(beat>=64) {
        markTime(0);
        int saved=SaveDC(canvas);
        IntersectClipRect(canvas,0,0,1920,1080);
        if(beat>=209 && !roofPlate) shot=secondVerse(beat);
        else ending(shot);
        RestoreDC(canvas,saved);
        markTime(2);
        sendDib(&screen,beat);
    } else {
        heldDrawing=0;
        int n=filmFrame<CONTACT_FRAME?(int)(seconds*8+1e-6):-1;
        if(n>=0)opening(n);
        walk(seconds,n);
        // At the first lyric the static pose has replaced both moving cels.
        // Reuse the first available plate as a white-on-black text mask.
        if(beat>=63.35) {
            PatBlt(canvas,0,0,1920,1080,BLACKNESS);
            sendDib(exposures,beat);
            cached[0]=-1;
            uniforms[1].z=1;
        }
        ID3D11ShaderResourceView *layers[]={n<0?cel.view:exposures[n&1].view,exposures[0].view};
        ID3D11DeviceContext_PSSetShaderResources(ctx,1,2,layers);
        D3D11_VIEWPORT full={0,0,1920,1080,0,1};
        pass(firstPass,scene,&full,&city);
    }
    float light=clamp(beat/2.6)*(1-ease((beat-(BEATS-2.6))/2.4));
    uniforms[3]=(Vec){light,gateWeave(filmFrame+8031)*.85f,gateWeave(filmFrame),shot};
    float w=outputWidth,h=outputHeight;
    int a=viewWidth*9,b=viewHeight*16;
    if(a!=b) {
        static const float black[4];
        ID3D11DeviceContext_ClearRenderTargetView(ctx,display,black);
        if(a>b)w*=b/(float)a;
        else h*=a/(float)b;
    }
    D3D11_VIEWPORT rect={(outputWidth-w)*.5f,(outputHeight-h)*.5f,w,h,0,1};
    uniforms[5]=(Vec){rect.TopLeftX,rect.TopLeftY,w,h};
    pass(display,tape,&rect,&screen);
}
static int option(const char *name) {
    const char *p=GetCommandLineA();
    // Skip the executable path even when the parent directory has spaces.
    int quote=0;
    while (*p) {
        if (*p=='"') quote=!quote;
        if (!quote && *p==' ') {
            while (*p==' ') ++p;
            const char *q=p,*n=name;
            while (*n && *q==*n) { ++n; ++q; }
            if (!*n && (!*q || *q==' ')) return 1;
        } else ++p;
    }
    return 0;
}
static void quit(int code) {
    closeAudio();
    ExitProcess(code);
}

static void play(HWND win,int report) {
    LARGE_INTEGER freq,begin,now,started;
    static struct { DWORD slot, audio, before, drawn, presented; } trace[FRAME_COUNT+32];
    QueryPerformanceFrequency(&freq);
    // A machine with no playback endpoint can still display the show.
    // The same mixer runs. The capture clock is the performance counter.
    const int visualClock=!device && !report;
    int last=-1, paused=0, redraw=1, frames=0, syncs=0;
    double position=0, previousAudio=-1;
    int dragging=0, showBar=0, wrapped=0, exposure=-1, poses=0, swaps=0;
    // Collection sites are shared with the diagnostics build. The optimizer
    // discards the counters once their only consumer is disabled.
    (void)frames; (void)syncs; (void)poses; (void)trace;
    DWORD motion=GetTickCount()-2000;
    // Warm both shader paths before starting audio, once the window is ready.
    for (;;) {
        MSG startup;
        while (PeekMessageA(&startup,NULL,0,0,PM_REMOVE)) DispatchMessageA(&startup);
        if (!IsWindow(win)) quit(report?4:0);
        if (IsIconic(win)) { Sleep(50); continue; }
        draw(22.05);
        draw(17.);
        draw(0);
        dx(IDXGISwapChain_Present(chain,0,0));
        break;
    }
    opening(1);

    pauseAudio(0);
    QueryPerformanceCounter(&begin);
    started=begin;
    for (;;) {
        RECT client;
        if (GetClientRect(win,&client) && client.right>0 && client.bottom>0 &&
            (client.right!=viewWidth || client.bottom!=viewHeight)) {
            viewWidth=client.right; viewHeight=client.bottom;
            redraw=1;
        }
        MSG msg;
        while (PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) {
            int key=msg.message==WM_KEYDOWN && !(msg.lParam&(1<<30));
            if (key && msg.wParam==VK_ESCAPE) quit(report?4:0);
            int pointer=msg.message==WM_LBUTTONDOWN || msg.message==WM_MOUSEMOVE || msg.message==WM_LBUTTONUP;
            if (pointer && !report) {
                motion=GetTickCount();
                if (msg.message==WM_LBUTTONDOWN && (short)HIWORD(msg.lParam)>viewHeight-30) {
                    dragging=1;
                    SetCapture(win);
                    pauseAudio(1);
                }
                if (dragging) {
                    position=clamp(((short)LOWORD(msg.lParam)-viewWidth*.02f)/(viewWidth*.96f))*(period-1./44100.);
                    redraw=1;
                    if (msg.message==WM_LBUTTONUP || !(msg.wParam&MK_LBUTTON)) {
                        dragging=0;
                        ReleaseCapture();
                        seekAudio(position,paused);
                        previousAudio=-1;
                    }
                    continue;
                }
            }
            if (!report && !dragging && ((key && msg.wParam==VK_SPACE) || msg.message==WM_LBUTTONDOWN)) {
                paused=!paused;
                pauseAudio(paused);
                redraw=1;
            }
            if (!report && !dragging && key && (msg.wParam==VK_HOME || msg.wParam==VK_LEFT || msg.wParam==VK_RIGHT)) {
                double step=paused?1./FPS:1.;
                position=msg.wParam==VK_HOME?0:fmod(position+period+(msg.wParam==VK_LEFT?-step:step),period);
                seekAudio(position,paused);
                previousAudio=-1; redraw=1;
            }
            if (!report && key && msg.wParam=='B') { background=!background; redraw=1; }
            if (msg.message==WM_PAINT) redraw=1;
            DispatchMessageA(&msg);
        }
        if (!IsWindow(win)) quit(report?4:0);
        if (dragging && GetCapture()!=win) {
            dragging=0;
            seekAudio(position,paused);
            previousAudio=-1;
        }
        if (!device && !visualClock) {
            if (!report && !once)
                MessageBoxA(win,"Unable to play stereo audio. Check the output device.",title,MB_ICONERROR);
            quit(5);
        }
        QueryPerformanceCounter(&now);
        double elapsed=(now.QuadPart-begin.QuadPart)/(double)freq.QuadPart;
        begin=now;
        int bar=!report && (dragging || paused || GetTickCount()-motion<1450);
        if (bar!=showBar) { showBar=bar; redraw=1; }
        if (!dragging && !paused && !waitingForMix(0)) {
            double stamp;
            if (audioTime(&stamp)) {
                if (stamp!=previousAudio) ++syncs;
                if (previousAudio>period-1 && stamp<1) ++wrapped;
                previousAudio=stamp;
                // A USB device can repeat a position before resuming.
                // Hold the matching picture until the sample clock moves.
                position=stamp;
            } else position+=elapsed;
        }
        if (position>=period || (report && wrapped)) {
            if (report || once) quit(0);
            position=fmod(position,period);
        }
        if (IsIconic(win)) { redraw=1; Sleep(25); continue; }
        int frame=(int)(position*FPS+1e-7);
        if (frame==last && !redraw) {
            // Rasterize the next exposure during the current cel's hold, so
            // the 30–40 ms GDI pass does not shift its presentation time.
            int next=exposure+1;
            if (!paused && !dragging && next>0 && next<117 && cached[next&1]!=next) {
                opening(next);
            } else Sleep(2);
            continue;
        }
        if (frame!=last) ++frames;
        last=frame;
        // Composite every film frame, even when the drawing is held.
        // Sample at frame boundaries so audio buffer granularity cannot
        // perturb the camera speed relative to the exported film.
        int n=frame<CONTACT_FRAME?frame/3:-1;
        if (n>=0 && exposure!=n) ++poses;
        exposure=n;
        redraw=0;
        uniforms[4]=(Vec){showBar?.02+.96*position/period:-1,viewWidth,viewHeight,0};
        draw(frame/(double)FPS);
        LARGE_INTEGER drawn;
        if (report) QueryPerformanceCounter(&drawn);
        dx(IDXGISwapChain_Present(chain,0,0));
        if (report && swaps<(FRAME_COUNT+32)) {
            LARGE_INTEGER presented;
            QueryPerformanceCounter(&presented);
            #define MICRO(t) ((DWORD)(((t).QuadPart-started.QuadPart)*1000000/freq.QuadPart))
            trace[swaps].slot=frame;
            trace[swaps].audio=(DWORD)(position*1000000+.5);
            trace[swaps].before=MICRO(now);
            trace[swaps].drawn=MICRO(drawn);
            trace[swaps].presented=MICRO(presented);
            #undef MICRO
        }
        ++swaps;
    }
}
void start(void) {
    viewWidth=WIDTH; viewHeight=HEIGHT;
    cached[0]=cached[1]=-1;
    const int report=0;
    once=option("--once");
    HANDLE worker=CreateThread(NULL,0,prepareShow,NULL,0,NULL);
    check(worker);
    CloseHandle(worker);
    openAudio();
    SetProcessDPIAware();
    // Keep a 960 x 540 picture inside the native, resizable window.
    RECT frame={0,0,WIDTH,HEIGHT};
    check(AdjustWindowRect(&frame,WS_OVERLAPPEDWINDOW,FALSE));
    int w=frame.right-frame.left,h=frame.bottom-frame.top;
    HINSTANCE inst=GetModuleHandleA(NULL);
    WNDCLASSA klass={.style=CS_OWNDC,.lpfnWndProc=DefWindowProcA,.hInstance=inst,
                     .hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH),
                     .hCursor=LoadCursor(NULL,IDC_ARROW),.lpszClassName="GETWILDPlayer"};
    check(RegisterClassA(&klass)!=0);
    HWND win=CreateWindowA(klass.lpszClassName,title,WS_OVERLAPPEDWINDOW,
        (GetSystemMetrics(SM_CXSCREEN)-w)/2,(GetSystemMetrics(SM_CYSCREEN)-h)/2,
        w,h,NULL,NULL,inst,NULL);
    check(win!=NULL);
    if (!testing && !movie) {
        ShowWindow(win,SW_SHOW);
        UpdateWindow(win);
    }
    HDC dc=GetDC(win);
    setup(win,dc);
    startAudio();

    play(win,report);
}
