/* Popping Bubbles v2 - Windows screensaver drawn on the graphics card (Direct3D 11).
   /s        full screen (all monitors)
   /p <hwnd> little preview in the Screen Saver Settings box
   /c        settings window (also with no arguments)
   /t <sec>  speed test: runs full screen, then writes speedtest.txt + 2 screenshots next to this file */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <d3dcompiler.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <psapi.h>
#include <stdio.h>
#include "sim.h"
#include "shader_src.h"

#ifndef DXGI_SWAP_EFFECT_FLIP_DISCARD
#define DXGI_SWAP_EFFECT_FLIP_DISCARD ((DXGI_SWAP_EFFECT)4)
#endif

#define REGKEY "Software\\PoppingBubbles"
enum { M_CONFIG, M_SAVER, M_PREVIEW, M_TEST };
static int gMode = M_CONFIG;
static int gCount = 14, gPop = 60, gSound = 0;
static int gSizeMode = 1;      /* 0 = all the same size, 1 = varied (bell curve) */
static int gSizeAvg = 17;      /* average bubble width, % of screen height */
static int gSizeSpread = 25;   /* how much sizes vary, % of the average */
static int gColorMode = 0;     /* 0 = each bubble its own colour, 1 = rainbow film */

/* ================= settings ================= */
static DWORD regGet(HKEY k, const char *n, DWORD def) {
    DWORD v, sz = sizeof v, t;
    if (k && RegQueryValueExA(k, n, NULL, &t, (BYTE *)&v, &sz) == ERROR_SUCCESS && t == REG_DWORD) return v;
    return def;
}
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static void loadSettings(void) {
    HKEY k = NULL;
    RegOpenKeyExA(HKEY_CURRENT_USER, REGKEY, 0, KEY_READ, &k);
    gCount = clampi((int)regGet(k, "Bubbles", 14), 3, 40);
    gSizeMode = regGet(k, "SizeMode", 1) != 0;
    gSizeAvg = clampi((int)regGet(k, "SizeAverage", 17), 4, 30);
    gSizeSpread = clampi((int)regGet(k, "SizeVariety", 25), 5, 60);
    gColorMode = regGet(k, "ColorMode", 0) != 0;
    gPop = clampi((int)regGet(k, "PopRate", 60), 0, 100);
    gSound = regGet(k, "Sound", 0) != 0;
    if (k) RegCloseKey(k);
}
static void saveSettings(void) {
    HKEY k; DWORD v;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, REGKEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    v = gCount; RegSetValueExA(k, "Bubbles", 0, REG_DWORD, (BYTE *)&v, sizeof v);
    v = gSizeMode;   RegSetValueExA(k, "SizeMode", 0, REG_DWORD, (BYTE *)&v, sizeof v);
    v = gSizeAvg;    RegSetValueExA(k, "SizeAverage", 0, REG_DWORD, (BYTE *)&v, sizeof v);
    v = gSizeSpread; RegSetValueExA(k, "SizeVariety", 0, REG_DWORD, (BYTE *)&v, sizeof v);
    v = gColorMode;  RegSetValueExA(k, "ColorMode", 0, REG_DWORD, (BYTE *)&v, sizeof v);
    v = gPop;   RegSetValueExA(k, "PopRate", 0, REG_DWORD, (BYTE *)&v, sizeof v);
    v = gSound; RegSetValueExA(k, "Sound", 0, REG_DWORD, (BYTE *)&v, sizeof v);
    RegCloseKey(k);
}

/* ================= pop sound (made in code, played by Windows) ================= */
#define NSND 4
static BYTE *gWav[NSND];
static void makeSounds(void) {
    const int rate = 22050, n = rate / 10;
    static float tmp[22050 / 10];
    for (int v = 0; v < NSND; v++) {
        BYTE *buf = (BYTE *)calloc(1, 44 + n * 2);
        DWORD *d32; WORD *d16;
        memcpy(buf, "RIFF", 4); d32 = (DWORD *)(buf + 4); *d32 = 36 + n * 2;
        memcpy(buf + 8, "WAVEfmt ", 8); d32 = (DWORD *)(buf + 16); *d32 = 16;
        d16 = (WORD *)(buf + 20); d16[0] = 1; d16[1] = 1;
        d32 = (DWORD *)(buf + 24); d32[0] = rate; d32[1] = rate * 2;
        d16 = (WORD *)(buf + 32); d16[0] = 2; d16[1] = 16;
        memcpy(buf + 36, "data", 4); d32 = (DWORD *)(buf + 40); *d32 = n * 2;
        short *s = (short *)(buf + 44);
        float f = 1400.f + v * 600.f, w = 2 * 3.14159265f * f / rate, rr = .93f, c1 = 2 * rr * cosf(w), c2 = -rr * rr;
        float y1 = 0, y2 = 0, ph = 0, fs = 500.f + v * 180.f, peak = 1e-6f;
        uint32_t seed = 1234567u + v * 777u;
        for (int i = 0; i < n; i++) {
            float t = (float)i / rate;
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            float noise = ((seed >> 8) / 8388608.f - 1.f) * powf(1 - fminf(t / .06f, 1), 3);
            float y = noise + c1 * y1 + c2 * y2; y2 = y1; y1 = y;
            float freq = fs * powf(150.f / fs, fminf(t / .08f, 1)); ph += 2 * 3.14159265f * freq / rate;
            tmp[i] = y * .08f + sinf(ph) * expf(-t * 55) * .5f;
            if (fabsf(tmp[i]) > peak) peak = fabsf(tmp[i]);
        }
        for (int i = 0; i < n; i++) s[i] = (short)(tmp[i] / peak * 0.55f * 32767);
        gWav[v] = buf;
    }
}
static DWORD gLastSound;
static unsigned long gPops;
static void onPop(float radius) {
    gPops++;
    if (!gSound || gMode != M_SAVER) return;
    DWORD now = GetTickCount();
    if (now - gLastSound < 40) return;
    gLastSound = now;
    int v = radius > 150 ? 0 : radius > 100 ? 1 : radius > 60 ? 2 : 3;
    PlaySoundA((LPCSTR)gWav[v], NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

/* ================= graphics card setup ================= */
typedef struct { float cx, cy, size, kind; float p[4]; float q[4]; } Inst;
#define MAXINST 12000
static Inst gInst[MAXINST];

static ID3D11Device *gDev; static ID3D11DeviceContext *gCtx;
static IDXGISwapChain1 *gSC; static ID3D11RenderTargetView *gRTV;
static ID3D11VertexShader *gVS; static ID3D11PixelShader *gPS; static ID3D11InputLayout *gIL;
static ID3D11Buffer *gIB, *gCB; static ID3D11BlendState *gBlend; static ID3D11RasterizerState *gRast;
static HANDLE gWait; static int gW, gH;
static char gGpuName[128] = "?", gSwapKind[64] = "?";
static D3D_FEATURE_LEVEL gFL;

typedef HRESULT(WINAPI *PFN_Compile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
static char gErr[512];

static ID3DBlob *compile(PFN_Compile fn, const char *entry, const char *target) {
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr = fn(g_shader, sizeof(g_shader) - 1, "bubbles", NULL, NULL, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
    if (FAILED(hr)) {
        snprintf(gErr, sizeof gErr, "shader %s failed: %s", entry, err ? (const char *)ID3D10Blob_GetBufferPointer(err) : "?");
        code = NULL;
    }
    if (err) ID3D10Blob_Release(err);
    return code;
}

static int initGPU(HWND hwnd, int w, int h) {
    gW = w; gH = h;
    D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, flags, fls, 3, D3D11_SDK_VERSION, &gDev, &gFL, &gCtx);
    if (FAILED(hr)) hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, flags, fls, 3, D3D11_SDK_VERSION, &gDev, &gFL, &gCtx);
    if (FAILED(hr)) { strcpy(gErr, "no Direct3D 11 device"); return 0; }

    IDXGIDevice *dxd = NULL; IDXGIAdapter *ad = NULL; IDXGIFactory2 *fac = NULL;
    ID3D11Device_QueryInterface(gDev, &IID_IDXGIDevice, (void **)&dxd);
    IDXGIDevice_GetAdapter(dxd, &ad);
    DXGI_ADAPTER_DESC ades; IDXGIAdapter_GetDesc(ad, &ades);
    WideCharToMultiByte(CP_UTF8, 0, ades.Description, -1, gGpuName, sizeof gGpuName, NULL, NULL);
    if (FAILED(IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory2, (void **)&fac))) { strcpy(gErr, "no DXGI 1.2 factory"); return 0; }

    DXGI_SWAP_CHAIN_DESC1 sd; ZeroMemory(&sd, sizeof sd);
    sd.Width = w; sd.Height = h; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.Scaling = DXGI_SCALING_STRETCH;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    hr = IDXGIFactory2_CreateSwapChainForHwnd(fac, (IUnknown *)gDev, hwnd, &sd, NULL, NULL, &gSC);
    strcpy(gSwapKind, "flip-discard + frame-latency wait");
    if (FAILED(hr)) {
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        hr = IDXGIFactory2_CreateSwapChainForHwnd(fac, (IUnknown *)gDev, hwnd, &sd, NULL, NULL, &gSC);
        strcpy(gSwapKind, "flip-sequential + frame-latency wait");
    }
    if (FAILED(hr)) {
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; sd.BufferCount = 1; sd.Flags = 0;
        hr = IDXGIFactory2_CreateSwapChainForHwnd(fac, (IUnknown *)gDev, hwnd, &sd, NULL, NULL, &gSC);
        strcpy(gSwapKind, "classic discard");
    }
    if (FAILED(hr)) { snprintf(gErr, sizeof gErr, "swap chain failed 0x%08lx", (unsigned long)hr); return 0; }
    IDXGIFactory2_MakeWindowAssociation(fac, hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    if (sd.Flags) {
        IDXGISwapChain2 *sc2 = NULL;
        if (SUCCEEDED(IDXGISwapChain1_QueryInterface(gSC, &IID_IDXGISwapChain2, (void **)&sc2))) {
            IDXGISwapChain2_SetMaximumFrameLatency(sc2, 1);
            gWait = IDXGISwapChain2_GetFrameLatencyWaitableObject(sc2);
            IDXGISwapChain2_Release(sc2);
        }
    }
    IDXGIFactory2_Release(fac); IDXGIAdapter_Release(ad); IDXGIDevice_Release(dxd);

    ID3D11Texture2D *bb = NULL;
    IDXGISwapChain1_GetBuffer(gSC, 0, &IID_ID3D11Texture2D, (void **)&bb);
    ID3D11Device_CreateRenderTargetView(gDev, (ID3D11Resource *)bb, NULL, &gRTV);
    ID3D11Texture2D_Release(bb);

    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll");
    if (!dc) dc = LoadLibraryA("d3dcompiler_43.dll");
    PFN_Compile fn = dc ? (PFN_Compile)(void *)GetProcAddress(dc, "D3DCompile") : NULL;
    if (!fn) { strcpy(gErr, "d3dcompiler_47.dll missing"); return 0; }
    ID3DBlob *vsb = compile(fn, "vs", "vs_4_0"), *psb = compile(fn, "ps", "ps_4_0");
    if (!vsb || !psb) return 0;
    ID3D11Device_CreateVertexShader(gDev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &gVS);
    ID3D11Device_CreatePixelShader(gDev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &gPS);
    D3D11_INPUT_ELEMENT_DESC el[] = {
        { "POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "SIZE", 0, DXGI_FORMAT_R32_FLOAT, 0, 8, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "KIND", 0, DXGI_FORMAT_R32_FLOAT, 0, 12, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "PRM", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "COL", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
    };
    hr = ID3D11Device_CreateInputLayout(gDev, el, 5, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), &gIL);
    ID3D10Blob_Release(vsb); ID3D10Blob_Release(psb);
    if (FAILED(hr) || !gVS || !gPS) { strcpy(gErr, "shader setup failed"); return 0; }

    D3D11_BUFFER_DESC bd; ZeroMemory(&bd, sizeof bd);
    bd.ByteWidth = sizeof gInst; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Device_CreateBuffer(gDev, &bd, NULL, &gIB);
    ZeroMemory(&bd, sizeof bd);
    bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ID3D11Device_CreateBuffer(gDev, &bd, NULL, &gCB);

    D3D11_BLEND_DESC bl; ZeroMemory(&bl, sizeof bl);
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ID3D11Device_CreateBlendState(gDev, &bl, &gBlend);
    D3D11_RASTERIZER_DESC rs; ZeroMemory(&rs, sizeof rs);
    rs.FillMode = D3D11_FILL_SOLID; rs.CullMode = D3D11_CULL_NONE; rs.DepthClipEnable = TRUE;
    ID3D11Device_CreateRasterizerState(gDev, &rs, &gRast);
    return 1;
}

/* ================= bubbles: one world per monitor ================= */
#define MAXMON 8
static PBWorld *gWorld[MAXMON]; static int gNW;
static RECT gMonRect[MAXMON]; static char gMonName[MAXMON][40]; static int gMonHz[MAXMON]; static int gNM;
static int gOrgX, gOrgY;

static BOOL CALLBACK monCb(HMONITOR hm, HDC dc, LPRECT rc, LPARAM lp) {
    (void)dc; (void)rc; (void)lp;
    if (gNM >= MAXMON) return FALSE;
    MONITORINFOEXA mi; mi.cbSize = sizeof mi; GetMonitorInfoA(hm, (MONITORINFO *)&mi);
    gMonRect[gNM] = mi.rcMonitor;
    strncpy(gMonName[gNM], mi.szDevice, 39);
    DEVMODEA dm; ZeroMemory(&dm, sizeof dm); dm.dmSize = sizeof dm;
    gMonHz[gNM] = EnumDisplaySettingsA(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) ? (int)dm.dmDisplayFrequency : 0;
    gNM++;
    return TRUE;
}
static void makeWorlds(int fullscreen) {
    uint32_t seed = (uint32_t)GetTickCount() * 2654435761u + 12345u;
    if (fullscreen) {
        for (int i = 0; i < gNM; i++) {
            PBWorld *w = (PBWorld *)calloc(1, sizeof(PBWorld));
            RECT r = gMonRect[i];
            pb_init(w, (float)(r.left - gOrgX), (float)(r.top - gOrgY), r.right - r.left, r.bottom - r.top, gCount, gPop / 100.f, seed + i * 7919u);
            w->sizeMode = gSizeMode; w->sizeAvg = gSizeAvg / 200.f; w->sizeSpread = gSizeSpread / 100.f; w->colorMode = gColorMode; w->onPop = onPop;
            gWorld[gNW++] = w;
        }
    } else {
        PBWorld *w = (PBWorld *)calloc(1, sizeof(PBWorld));
        pb_init(w, 0, 0, gW, gH, gCount, gPop / 100.f, seed);
        w->sizeMode = gSizeMode; w->sizeAvg = gSizeAvg / 200.f; w->sizeSpread = gSizeSpread / 100.f; w->colorMode = gColorMode; w->onPop = onPop;
        gWorld[gNW++] = w;
    }
}

static void hsl(float h, float s, float l, float *o) {
    h = fmodf(h, 360.f); if (h < 0) h += 360.f;
    float c = (1 - fabsf(2 * l - 1)) * s, hp = h / 60.f, x = c * (1 - fabsf(fmodf(hp, 2.f) - 1)), m = l - c / 2;
    float R = 0, G = 0, B = 0;
    if (hp < 1) { R = c; G = x; } else if (hp < 2) { R = x; G = c; } else if (hp < 3) { G = c; B = x; }
    else if (hp < 4) { G = x; B = c; } else if (hp < 5) { R = x; B = c; } else { R = c; B = x; }
    o[0] = R + m; o[1] = G + m; o[2] = B + m;
}

static int buildInstances(void) {
    int n = 0;
    for (int wi = 0; wi < gNW; wi++) {
        PBWorld *w = gWorld[wi];
        float lk = w->base / 900.f + .25f;
        for (int i = 0; i < w->nb && n < MAXINST; i++) {
            PBBubble *b = &w->b[i];
            float g = pb_growth(b->age); if (g < .004f) continue;
            float R = b->r * g, al, ac; pb_shape(b, &al, &ac);
            Inst *s = &gInst[n++];
            s->cx = w->ox + b->x; s->cy = w->oy + b->y; s->size = R * fmaxf(al, ac) + 2; s->kind = 0;
            s->p[0] = R; s->p[1] = b->rot; s->p[2] = b->seed; s->p[3] = fminf(1.f, b->age / .35f);
            s->q[0] = b->sqAng; s->q[1] = al; s->q[2] = ac; s->q[3] = b->hue;
        }
        for (int i = 0; i < w->nr && n < MAXINST; i++) {
            PBRing *r = &w->rings[i]; float k = 1 - r->t, rr = r->r * (1 + r->t * .35f), lw = (2.5f * k + .3f) * lk;
            Inst *s = &gInst[n++];
            s->cx = w->ox + r->x; s->cy = w->oy + r->y; s->size = rr + lw + 2; s->kind = 1;
            s->p[0] = rr; s->p[1] = lw; s->p[2] = .55f * k; s->p[3] = 0;
            s->q[0] = s->q[1] = s->q[2] = 1; s->q[3] = 0;
        }
        for (int i = 0; i < w->ns && n < MAXINST; i++) {
            PBShard *h = &w->shards[i]; float k = 1 - h->age / h->life, lw = (2 * k + .4f) * lk;
            Inst *s = &gInst[n++];
            s->cx = w->ox + h->x + cosf(h->a) * h->r; s->cy = w->oy + h->y + sinf(h->a) * h->r;
            s->size = h->r * h->span * .5f + lw + 2; s->kind = 2;
            s->p[0] = h->r; s->p[1] = lw; s->p[2] = .75f * k; s->p[3] = h->a;
            hsl(h->hue, 1, .72f, s->q); s->q[3] = h->span;
        }
        for (int i = 0; i < w->nd && n < MAXINST; i++) {
            PBDrop *d = &w->drops[i]; float k = 1 - d->age / d->life;
            Inst *s = &gInst[n++];
            s->cx = w->ox + d->x; s->cy = w->oy + d->y; s->size = d->size + 2; s->kind = 3;
            s->p[0] = d->size; s->p[1] = 0; s->p[2] = .9f * k; s->p[3] = 0;
            hsl(d->hue, .9f, .8f, s->q); s->q[3] = 0;
        }
    }
    return n;
}

/* ================= speed test bookkeeping ================= */
static ID3D11Query *qDis[4], *qBeg[4], *qEnd[4];
static double tGpuMs; static int tGpuN;
static double tDur = 20; static long tFrames; static double tWorst;
static double *tFt; static int tFtN;
static ULONGLONG cpu0;
static int tShot;
static char gExeDir[MAX_PATH];

static ULONGLONG cpuTime(void) {
    FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
    return (((ULONGLONG)k.dwHighDateTime << 32) | k.dwLowDateTime) + (((ULONGLONG)u.dwHighDateTime << 32) | u.dwLowDateTime);
}
static void saveShot(const char *name) {
    ID3D11Texture2D *bb = NULL, *st = NULL;
    if (FAILED(IDXGISwapChain1_GetBuffer(gSC, 0, &IID_ID3D11Texture2D, (void **)&bb))) return;
    D3D11_TEXTURE2D_DESC td; ID3D11Texture2D_GetDesc(bb, &td);
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(gDev, &td, NULL, &st))) { ID3D11Texture2D_Release(bb); return; }
    ID3D11DeviceContext_CopyResource(gCtx, (ID3D11Resource *)st, (ID3D11Resource *)bb);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ID3D11DeviceContext_Map(gCtx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
        int W2 = td.Width / 2, H2 = td.Height / 2, stride = (W2 * 3 + 3) & ~3;
        char path[MAX_PATH]; snprintf(path, sizeof path, "%s%s", gExeDir, name);
        FILE *f = fopen(path, "wb");
        if (f) {
            BITMAPFILEHEADER fh; BITMAPINFOHEADER ih; ZeroMemory(&fh, sizeof fh); ZeroMemory(&ih, sizeof ih);
            fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + stride * H2;
            ih.biSize = sizeof ih; ih.biWidth = W2; ih.biHeight = H2; ih.biPlanes = 1; ih.biBitCount = 24;
            fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
            BYTE *row = (BYTE *)calloc(1, stride);
            for (int y = H2 - 1; y >= 0; y--) {
                const BYTE *s0 = (const BYTE *)m.pData + (size_t)(y * 2) * m.RowPitch, *s1 = s0 + m.RowPitch;
                for (int x = 0; x < W2; x++)
                    for (int c = 0; c < 3; c++)
                        row[x * 3 + c] = (BYTE)((s0[x * 8 + c] + s0[x * 8 + 4 + c] + s1[x * 8 + c] + s1[x * 8 + 4 + c]) / 4);
                fwrite(row, stride, 1, f);
            }
            free(row); fclose(f);
        }
        ID3D11DeviceContext_Unmap(gCtx, (ID3D11Resource *)st, 0);
    }
    ID3D11Texture2D_Release(st); ID3D11Texture2D_Release(bb);
}
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static void writeReport(double wall) {
    char path[MAX_PATH]; snprintf(path, sizeof path, "%sspeedtest.txt", gExeDir);
    FILE *f = fopen(path, "w"); if (!f) return;
    SYSTEM_INFO si; GetSystemInfo(&si);
    PROCESS_MEMORY_COUNTERS_EX pm; ZeroMemory(&pm, sizeof pm); pm.cb = sizeof pm;
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pm, sizeof pm);
    double cpuSec = (cpuTime() - cpu0) / 1e7;
    qsort(tFt, tFtN, sizeof(double), cmpd);
    double med = tFtN ? tFt[tFtN / 2] : 0, p99 = tFtN ? tFt[(int)(tFtN * .99)] : 0;
    int hitch = 0; for (int i = 0; i < tFtN; i++) if (tFt[i] > med * 1.6) hitch++;
    int bubbles = 0; for (int i = 0; i < gNW; i++) bubbles += gWorld[i]->nb;
    fprintf(f, "Popping Bubbles v2 speed test\n=============================\n");
    fprintf(f, "Graphics card : %s (feature level %x.%x)\n", gGpuName, (gFL >> 12) & 15, (gFL >> 8) & 15);
    fprintf(f, "Presentation  : %s\n", gSwapKind);
    fprintf(f, "Drawing area  : %d x %d pixels across %d monitor(s)\n", gW, gH, gNM);
    for (int i = 0; i < gNM; i++)
        fprintf(f, "  monitor %d   : %ld x %ld at %d Hz  (%s)\n", i + 1, gMonRect[i].right - gMonRect[i].left, gMonRect[i].bottom - gMonRect[i].top, gMonHz[i], gMonName[i]);
    fprintf(f, "Test length   : %.1f s, %ld frames\n", wall, tFrames);
    fprintf(f, "Frame rate    : %.1f fps average\n", tFrames / wall);
    fprintf(f, "Frame time    : median %.2f ms, 99%% under %.2f ms, worst %.2f ms\n", med, p99, tWorst);
    fprintf(f, "Hitches       : %d frames took over 1.6x the median\n", hitch);
    fprintf(f, "CPU use       : %.1f%% of one core  (%.2f%% of the whole %lu-thread CPU)\n", 100 * cpuSec / wall, 100 * cpuSec / wall / si.dwNumberOfProcessors, si.dwNumberOfProcessors);
    if (tGpuN) fprintf(f, "GPU draw time : %.3f ms per frame (%.1f%% of each frame)\n", tGpuMs / tGpuN, 100 * (tGpuMs / tGpuN) / (med > 0 ? med : 16.7));
    fprintf(f, "Memory        : %.1f MB private, %.1f MB peak working set\n", pm.PrivateUsage / 1048576.0, pm.PeakWorkingSetSize / 1048576.0);
    fprintf(f, "Bubbles now   : %d, pops during test: %lu\n", bubbles, gPops);
    fprintf(f, "Settings      : %d per screen, %s sizes, average %d%%, variety %d%%, %s colors, popping %d%%\n",
            gCount, gSizeMode ? "varied" : "same", gSizeAvg, gSizeSpread, gColorMode ? "rainbow" : "own", gPop);
    fclose(f);
}

/* ================= one frame ================= */
static LARGE_INTEGER gFreq, gLast, gT0;
static double gClock;
static int renderFrame(void) {
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    double dtd = (now.QuadPart - gLast.QuadPart) / (double)gFreq.QuadPart; gLast = now;
    float dt = (float)(dtd > .05 ? .05 : dtd);
    gClock += dt;
    for (int i = 0; i < gNW; i++) pb_step(gWorld[i], dt);
    int n = buildInstances();

    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ID3D11DeviceContext_Map(gCtx, (ID3D11Resource *)gIB, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        memcpy(m.pData, gInst, (size_t)n * sizeof(Inst));
        ID3D11DeviceContext_Unmap(gCtx, (ID3D11Resource *)gIB, 0);
    }
    float cb[8] = { (float)gW, (float)gH, (float)fmod(gClock, 4000.0), .35f, (float)gColorMode, 0, 0, 0 };
    ID3D11DeviceContext_UpdateSubresource(gCtx, (ID3D11Resource *)gCB, 0, NULL, cb, 0, 0);

    int qi = (int)(tFrames & 3);
    if (gMode == M_TEST && qDis[qi]) {
        ID3D11DeviceContext_Begin(gCtx, (ID3D11Asynchronous *)qDis[qi]);
        ID3D11DeviceContext_End(gCtx, (ID3D11Asynchronous *)qBeg[qi]);
    }
    const float black[4] = { 0, 0, 0, 1 };
    ID3D11DeviceContext_OMSetRenderTargets(gCtx, 1, &gRTV, NULL);
    ID3D11DeviceContext_ClearRenderTargetView(gCtx, gRTV, black);
    D3D11_VIEWPORT vp = { 0, 0, (float)gW, (float)gH, 0, 1 };
    ID3D11DeviceContext_RSSetViewports(gCtx, 1, &vp);
    ID3D11DeviceContext_RSSetState(gCtx, gRast);
    ID3D11DeviceContext_OMSetBlendState(gCtx, gBlend, NULL, 0xffffffff);
    if (n > 0) {
        UINT stride = sizeof(Inst), off = 0;
        ID3D11DeviceContext_IASetInputLayout(gCtx, gIL);
        ID3D11DeviceContext_IASetPrimitiveTopology(gCtx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ID3D11DeviceContext_IASetVertexBuffers(gCtx, 0, 1, &gIB, &stride, &off);
        ID3D11DeviceContext_VSSetShader(gCtx, gVS, NULL, 0);
        ID3D11DeviceContext_VSSetConstantBuffers(gCtx, 0, 1, &gCB);
        ID3D11DeviceContext_PSSetShader(gCtx, gPS, NULL, 0);
        ID3D11DeviceContext_PSSetConstantBuffers(gCtx, 0, 1, &gCB);
        ID3D11DeviceContext_DrawInstanced(gCtx, 4, n, 0, 0);
    }
    if (gMode == M_TEST) {
        if (qDis[qi]) {
            ID3D11DeviceContext_End(gCtx, (ID3D11Asynchronous *)qEnd[qi]);
            ID3D11DeviceContext_End(gCtx, (ID3D11Asynchronous *)qDis[qi]);
            if (tFrames >= 3) {
                int ri = (int)((tFrames + 1) & 3);
                D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj; UINT64 b0, b1;
                if (ID3D11DeviceContext_GetData(gCtx, (ID3D11Asynchronous *)qDis[ri], &dj, sizeof dj, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && !dj.Disjoint &&
                    ID3D11DeviceContext_GetData(gCtx, (ID3D11Asynchronous *)qBeg[ri], &b0, sizeof b0, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                    ID3D11DeviceContext_GetData(gCtx, (ID3D11Asynchronous *)qEnd[ri], &b1, sizeof b1, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK) {
                    tGpuMs += (b1 - b0) * 1000.0 / dj.Frequency; tGpuN++;
                }
            }
        }
        double el = (now.QuadPart - gT0.QuadPart) / (double)gFreq.QuadPart;
        if (tShot == 0 && el > tDur * .45) { saveShot("screenshot1.bmp"); tShot = 1; }
        if (tShot == 1 && el > tDur * .92) { saveShot("screenshot2.bmp"); tShot = 2; }
        if (tFrames > 0) {
            double ms = dtd * 1000; if (ms > tWorst && tFrames > 5) tWorst = ms;
            if (tFtN < 200000 && tFrames > 5) tFt[tFtN++] = ms;
        }
        tFrames++;
        if (el >= tDur) return 0;
    }
    HRESULT hr = IDXGISwapChain1_Present(gSC, 1, 0);
    if (hr == DXGI_STATUS_OCCLUDED) Sleep(100);
    else if (FAILED(hr)) return 0;
    return 1;
}

/* ================= the screensaver window ================= */
static POINT gMouse0; static DWORD gStartTick; static int gQuit;
static void closeSaver(HWND hwnd) { if (gMode == M_SAVER) { gQuit = 1; DestroyWindow(hwnd); } }

static LRESULT CALLBACK SaverProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SETCURSOR: if (gMode != M_PREVIEW) { SetCursor(NULL); return TRUE; } break;
    case WM_MOUSEMOVE:
        if (gMode == M_SAVER) {
            POINT p; GetCursorPos(&p);
            if (abs(p.x - gMouse0.x) + abs(p.y - gMouse0.y) > 10) closeSaver(hwnd);
        }
        return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (gMode == M_TEST && wp == VK_ESCAPE) { gQuit = 1; DestroyWindow(hwnd); return 0; }
        closeSaver(hwnd); return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_MOUSEWHEEL:
        closeSaver(hwnd); return 0;
    case WM_ACTIVATEAPP: if (!wp && GetTickCount() - gStartTick > 1500) closeSaver(hwnd); return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_SCREENSAVE || (wp & 0xFFF0) == SC_MONITORPOWER) return 0;
        break;
    case WM_DPICHANGED: return 0;              /* keep covering every monitor */
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY: gQuit = 1; PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static int runSaver(HINSTANCE hi, HWND parent) {
    WNDCLASSA wc; ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = SaverProc; wc.hInstance = hi; wc.lpszClassName = "PoppingBubbles2";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconA(hi, MAKEINTRESOURCEA(100));
    RegisterClassA(&wc);
    HWND hwnd; int w, h;
    if (parent) {
        RECT rc; GetClientRect(parent, &rc); w = rc.right; h = rc.bottom;
        hwnd = CreateWindowExA(0, wc.lpszClassName, "", WS_CHILD | WS_VISIBLE, 0, 0, w, h, parent, NULL, hi, NULL);
    } else {
        gOrgX = GetSystemMetrics(SM_XVIRTUALSCREEN); gOrgY = GetSystemMetrics(SM_YVIRTUALSCREEN);
        w = GetSystemMetrics(SM_CXVIRTUALSCREEN); h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        EnumDisplayMonitors(NULL, NULL, monCb, 0);
        hwnd = CreateWindowExA(WS_EX_TOPMOST, wc.lpszClassName, "Popping Bubbles", WS_POPUP | WS_VISIBLE, gOrgX, gOrgY, w, h, NULL, NULL, hi, NULL);
        if (hwnd) { SetForegroundWindow(hwnd); SetFocus(hwnd); }
        GetCursorPos(&gMouse0);
    }
    if (!hwnd || w < 1 || h < 1) return 1;
    gStartTick = GetTickCount();
    if (!initGPU(hwnd, w, h)) {
        if (gMode == M_TEST) { char p[MAX_PATH]; snprintf(p, sizeof p, "%sspeedtest.txt", gExeDir); FILE *f = fopen(p, "w"); if (f) { fprintf(f, "Could not start graphics: %s\n", gErr); fclose(f); } }
        if (hwnd) DestroyWindow(hwnd);
        return 1;
    }
    makeWorlds(parent == NULL);
    if (gMode == M_TEST) {
        D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, qt = { D3D11_QUERY_TIMESTAMP, 0 };
        for (int i = 0; i < 4; i++) {
            ID3D11Device_CreateQuery(gDev, &qd, &qDis[i]);
            ID3D11Device_CreateQuery(gDev, &qt, &qBeg[i]);
            ID3D11Device_CreateQuery(gDev, &qt, &qEnd[i]);
        }
        tFt = (double *)malloc(200000 * sizeof(double));
        cpu0 = cpuTime();
    }
    QueryPerformanceFrequency(&gFreq); QueryPerformanceCounter(&gLast); gT0 = gLast;
    MSG m;
    while (!gQuit) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { gQuit = 1; break; }
            TranslateMessage(&m); DispatchMessageA(&m);
        }
        if (gQuit) break;
        if (gWait) WaitForSingleObjectEx(gWait, 250, TRUE);   /* sleep until the screen wants a new frame */
        if (!renderFrame()) break;
    }
    if (gMode == M_TEST) {
        LARGE_INTEGER e; QueryPerformanceCounter(&e);
        writeReport((e.QuadPart - gT0.QuadPart) / (double)gFreq.QuadPart);
    }
    return 0;
}

/* ================= settings window ================= */
enum { ID_COUNT = 101, ID_AVG, ID_SPREAD, ID_POP, ID_COUNTV, ID_AVGV, ID_SPREADV, ID_POPV,
       ID_SAME, ID_VARIED, ID_OWNCOL, ID_RAINBOW, ID_NEVER, ID_LOW, ID_MED, ID_ALWAYS, ID_SOUND, ID_ABOUT };
static HWND hCount, hAvg, hSpread, hPop, hCountV, hAvgV, hSpreadV, hPopV, hSame, hVaried, hOwnCol, hRainbow, hSound, hSpreadL, gOwner;
static HFONT gFont;
static const char *popWord(int v) {
    return v == 0 ? "Never pops" : v < 20 ? "Rarely" : v < 45 ? "Sometimes" : v < 75 ? "Often" : v < 100 ? "Almost always" : "Always";
}
static int checked(HWND h) { return SendMessageA(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }
static void updateLabels(void) {
    char t[64];
    sprintf(t, "%d", (int)SendMessageA(hCount, TBM_GETPOS, 0, 0)); SetWindowTextA(hCountV, t);
    sprintf(t, "%d%% of screen height", (int)SendMessageA(hAvg, TBM_GETPOS, 0, 0)); SetWindowTextA(hAvgV, t);
    sprintf(t, "plus or minus %d%%", (int)SendMessageA(hSpread, TBM_GETPOS, 0, 0)); SetWindowTextA(hSpreadV, t);
    int p = (int)SendMessageA(hPop, TBM_GETPOS, 0, 0);
    sprintf(t, "%d%%  (%s)", p, popWord(p)); SetWindowTextA(hPopV, t);
    int varied = checked(hVaried);                      /* size variety only matters for varied sizes */
    EnableWindow(hSpread, varied); EnableWindow(hSpreadV, varied); EnableWindow(hSpreadL, varied);
}
static HWND mk(HWND p, const char *cls, const char *txt, DWORD st, int x, int y, int w, int h, int id, float s) {
    HWND c = CreateWindowExA(0, cls, txt, WS_CHILD | WS_VISIBLE | st, (int)(x * s), (int)(y * s), (int)(w * s), (int)(h * s),
                             p, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SendMessageA(c, WM_SETFONT, (WPARAM)gFont, TRUE);
    return c;
}
static HWND slider(HWND p, int y, int id, int lo, int hi, int freq, int pos, float s) {
    HWND h = mk(p, TRACKBAR_CLASSA, "", WS_TABSTOP | WS_GROUP | TBS_HORZ | TBS_AUTOTICKS, 10, y, 300, 32, id, s);
    SendMessageA(h, TBM_SETRANGE, TRUE, MAKELPARAM(lo, hi)); SendMessageA(h, TBM_SETTICFREQ, freq, 0);
    SendMessageA(h, TBM_SETPAGESIZE, 0, freq); SendMessageA(h, TBM_SETPOS, TRUE, pos);
    return h;
}
static HWND heading(HWND p, const char *txt, int y, float s) {
    HWND h = mk(p, "STATIC", txt, WS_GROUP, 16, y, 420, 20, -1, s);
    HFONT f; LOGFONTA lf; GetObjectA(gFont, sizeof lf, &lf); lf.lfWeight = FW_BOLD; f = CreateFontIndirectA(&lf);
    SendMessageA(h, WM_SETFONT, (WPARAM)f, TRUE);
    return h;
}
static void finishConfig(HWND hwnd) { if (gOwner) EnableWindow(gOwner, TRUE); DestroyWindow(hwnd); }
static LRESULT CALLBACK ConfigProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HDC dc = GetDC(hwnd); float s = GetDeviceCaps(dc, LOGPIXELSY) / 96.f; ReleaseDC(hwnd, dc);
        NONCLIENTMETRICSA ncm; ZeroMemory(&ncm, sizeof ncm); ncm.cbSize = sizeof ncm;
        SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
        gFont = CreateFontIndirectA(&ncm.lfMessageFont);
        heading(hwnd, "Bubbles on each screen", 12, s);
        hCount = slider(hwnd, 32, ID_COUNT, 3, 40, 5, gCount, s);
        hCountV = mk(hwnd, "STATIC", "", 0, 318, 38, 150, 20, ID_COUNTV, s);

        heading(hwnd, "Bubble size", 76, s);
        hSame = mk(hwnd, "BUTTON", "All the same size", WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON, 16, 96, 170, 22, ID_SAME, s);
        hVaried = mk(hwnd, "BUTTON", "Varied sizes (bell curve)", BS_AUTORADIOBUTTON, 196, 96, 240, 22, ID_VARIED, s);
        SendMessageA(gSizeMode ? hVaried : hSame, BM_SETCHECK, BST_CHECKED, 0);
        mk(hwnd, "STATIC", "Average size:", WS_GROUP, 16, 124, 300, 20, -1, s);
        hAvg = slider(hwnd, 142, ID_AVG, 4, 30, 2, gSizeAvg, s);
        hAvgV = mk(hwnd, "STATIC", "", 0, 318, 148, 160, 20, ID_AVGV, s);
        hSpreadL = mk(hwnd, "STATIC", "Size variety (how different the sizes are):", WS_GROUP, 16, 178, 400, 20, -1, s);
        hSpread = slider(hwnd, 196, ID_SPREAD, 5, 60, 5, gSizeSpread, s);
        hSpreadV = mk(hwnd, "STATIC", "", 0, 318, 202, 160, 20, ID_SPREADV, s);

        heading(hwnd, "Bubble colors", 240, s);
        hOwnCol = mk(hwnd, "BUTTON", "Each bubble its own color (like Windows)", WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON, 16, 260, 290, 22, ID_OWNCOL, s);
        hRainbow = mk(hwnd, "BUTTON", "Rainbow film", BS_AUTORADIOBUTTON, 316, 260, 160, 22, ID_RAINBOW, s);
        SendMessageA(gColorMode ? hRainbow : hOwnCol, BM_SETCHECK, BST_CHECKED, 0);

        heading(hwnd, "Popping rate (chance that a bump makes a bubble pop)", 298, s);
        hPop = slider(hwnd, 318, ID_POP, 0, 100, 10, gPop, s);
        hPopV = mk(hwnd, "STATIC", "", 0, 318, 324, 160, 20, ID_POPV, s);
        mk(hwnd, "BUTTON", "Never", WS_TABSTOP | WS_GROUP, 16, 354, 80, 28, ID_NEVER, s);
        mk(hwnd, "BUTTON", "Low", WS_TABSTOP, 104, 354, 80, 28, ID_LOW, s);
        mk(hwnd, "BUTTON", "Medium", WS_TABSTOP, 192, 354, 80, 28, ID_MED, s);
        mk(hwnd, "BUTTON", "Always", WS_TABSTOP, 280, 354, 80, 28, ID_ALWAYS, s);

        hSound = mk(hwnd, "BUTTON", "Play a little pop sound", WS_TABSTOP | WS_GROUP | BS_AUTOCHECKBOX, 16, 396, 300, 24, ID_SOUND, s);
        SendMessageA(hSound, BM_SETCHECK, gSound ? BST_CHECKED : BST_UNCHECKED, 0);

        mk(hwnd, "BUTTON", "About", WS_TABSTOP | WS_GROUP, 16, 438, 80, 30, ID_ABOUT, s);
        mk(hwnd, "BUTTON", "OK", WS_TABSTOP | BS_DEFPUSHBUTTON, 296, 438, 80, 30, IDOK, s);
        mk(hwnd, "BUTTON", "Cancel", WS_TABSTOP, 384, 438, 80, 30, IDCANCEL, s);
        updateLabels();
        return 0;
    }
    case WM_HSCROLL: updateLabels(); return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_SAME: case ID_VARIED: updateLabels(); return 0;
        case ID_NEVER: SendMessageA(hPop, TBM_SETPOS, TRUE, 0); updateLabels(); return 0;
        case ID_LOW: SendMessageA(hPop, TBM_SETPOS, TRUE, 25); updateLabels(); return 0;
        case ID_MED: SendMessageA(hPop, TBM_SETPOS, TRUE, 60); updateLabels(); return 0;
        case ID_ALWAYS: SendMessageA(hPop, TBM_SETPOS, TRUE, 100); updateLabels(); return 0;
        case ID_ABOUT:
            MessageBoxA(hwnd, "Popping Bubbles 2\n\nGlass soap bubbles drift on a black screen, drawn by your graphics card. "
                        "When two bubbles bump into each other, they may pop!\n\n"
                        "Bubble size: 'All the same size' makes every bubble the average size. "
                        "'Varied sizes' picks each size from a bell curve around the average; "
                        "size variety sets how wide the bell curve is.\n\n"
                        "Popping rate 0% = they only bounce, like the classic Windows Bubbles.\n"
                        "Popping rate 100% = every bump is a pop.", "About Popping Bubbles", MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDOK:
            gCount = (int)SendMessageA(hCount, TBM_GETPOS, 0, 0);
            gSizeMode = checked(hVaried);
            gSizeAvg = (int)SendMessageA(hAvg, TBM_GETPOS, 0, 0);
            gSizeSpread = (int)SendMessageA(hSpread, TBM_GETPOS, 0, 0);
            gColorMode = checked(hRainbow);
            gPop = (int)SendMessageA(hPop, TBM_GETPOS, 0, 0);
            gSound = checked(hSound);
            saveSettings(); finishConfig(hwnd); return 0;
        case IDCANCEL: finishConfig(hwnd); return 0;
        }
        break;
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)wp, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_CLOSE: finishConfig(hwnd); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}
static int gSnapConfig;   /* test helper: save a picture of the settings window, then close */
static void snapWindow(HWND hwnd, const char *name) {
    RECT rc; GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    HDC sdc = GetDC(NULL), mdc = CreateCompatibleDC(sdc);
    HBITMAP bm = CreateCompatibleBitmap(sdc, w, h); HGDIOBJ old = SelectObject(mdc, bm);
    PrintWindow(hwnd, mdc, 2 /* PW_RENDERFULLCONTENT */);
    BITMAPINFO bi; ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    int stride = (w * 3 + 3) & ~3; BYTE *px = (BYTE *)malloc((size_t)stride * h);
    SelectObject(mdc, old);
    GetDIBits(mdc, bm, 0, h, px, &bi, DIB_RGB_COLORS);
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s%s", gExeDir, name);
    FILE *f = fopen(path, "wb");
    if (f) {
        BITMAPFILEHEADER fh; ZeroMemory(&fh, sizeof fh);
        fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi.bmiHeader; fh.bfSize = fh.bfOffBits + stride * h;
        fwrite(&fh, sizeof fh, 1, f); fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f); fwrite(px, (size_t)stride * h, 1, f); fclose(f);
    }
    free(px); DeleteObject(bm); DeleteDC(mdc); ReleaseDC(NULL, sdc);
}
static int runConfig(HINSTANCE hi, HWND owner) {
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&ic);
    WNDCLASSA wc; ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = ConfigProc; wc.hInstance = hi; wc.lpszClassName = "PoppingBubbles2Config";
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE); wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconA(hi, MAKEINTRESOURCEA(100));
    RegisterClassA(&wc);
    HDC sdc = GetDC(NULL); float s = GetDeviceCaps(sdc, LOGPIXELSY) / 96.f; ReleaseDC(NULL, sdc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    RECT r = { 0, 0, (int)(480 * s), (int)(484 * s) };
    AdjustWindowRect(&r, style, FALSE);
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    gOwner = owner;
    HWND hwnd = CreateWindowExA(WS_EX_DLGMODALFRAME, wc.lpszClassName, "Popping Bubbles Settings", style, x, y, w, h, owner, NULL, hi, NULL);
    if (!hwnd) return 1;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd);
    MSG m;
    if (gSnapConfig) {
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 700) {
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
            Sleep(10);
        }
        snapWindow(hwnd, "settings-window.bmp");
        finishConfig(hwnd);
    }
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageA(hwnd, &m)) { TranslateMessage(&m); DispatchMessageA(&m); }
    }
    return 0;
}

/* ================= start here ================= */
static const char *skipSpace(const char *p) { while (*p == ':' || *p == ' ' || *p == '\t') p++; return p; }
int WINAPI WinMain(HINSTANCE hi, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev; (void)show;
    loadSettings();
    GetModuleFileNameA(NULL, gExeDir, MAX_PATH);
    char *sl = strrchr(gExeDir, '\\'); if (sl) sl[1] = 0;
    const char *c = cmd; while (*c == ' ' || *c == '"') c++;
    char opt = 0;
    if (*c == '/' || *c == '-') { opt = (char)(c[1] | 0x20); c += 2; }
    if (opt == 's' || opt == 't') {
        gMode = opt == 's' ? M_SAVER : M_TEST;
        if (gMode == M_TEST) { double d = atof(skipSpace(c)); if (d >= 3 && d <= 600) tDur = d; }
        if (gSound) makeSounds();
        timeBeginPeriod(1);
        int r = runSaver(hi, NULL);
        timeEndPeriod(1);
        return r;
    }
    if (opt == 'p') {
        HWND parent = (HWND)(INT_PTR)_strtoui64(skipSpace(c), NULL, 10);
        if (!parent || !IsWindow(parent)) return 0;
        gMode = M_PREVIEW; return runSaver(hi, parent);
    }
    HWND owner = NULL;
    if (opt == 'd') gSnapConfig = 1;
    if (opt == 'c') { owner = (HWND)(INT_PTR)_strtoui64(skipSpace(c), NULL, 10); if (owner && !IsWindow(owner)) owner = NULL; }
    return runConfig(hi, owner);
}
