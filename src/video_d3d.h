/*
 * Uscita video Direct3D 11. Il gioco produce un'immagine 320x200 a 256 colori (g_vga + g_pal);
 * lo shader fa la conversione palette -> colore, lo scaling e i filtri (nitido, morbido, scanline, CRT con curvatura).
 * Sopra si disegna lo strato del menu (g_ovl, 640x400 RGBA).
 * Se Direct3D 11 o il compilatore di shader non sono disponibili, loader.c torna al disegno GDI.
 * Incluso da loader.c.
 */
#define COBJMACROS
#include <initguid.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>

#define OVL_W 640
#define OVL_H 400
static uint32_t g_ovl[OVL_W * OVL_H];        /* strato del menu, ARGB premoltiplicato no: RGBA normale */
static volatile LONG g_ovl_dirty;

static ID3D11Device *g_dev;
static ID3D11DeviceContext *g_ctx;
static IDXGISwapChain *g_swap;
static ID3D11RenderTargetView *g_rtv;
static ID3D11Texture2D *g_t_idx, *g_t_pal, *g_t_ovl;
static ID3D11ShaderResourceView *g_s_idx, *g_s_pal, *g_s_ovl;
static ID3D11VertexShader *g_vs;
static ID3D11PixelShader *g_ps;
static ID3D11Buffer *g_cb;
static ID3D11SamplerState *g_samp_lin;
static int g_bb_w, g_bb_h;
static int g_d3d_ok;
/* artwork / cornice (artwork.h) */
static ID3D11Texture2D *g_t_art;
static ID3D11ShaderResourceView *g_s_art;
static int g_art_w, g_art_h, g_art_alpha;     /* g_art_alpha: l'immagine ha zone trasparenti (cornice con "finestra") */

typedef struct {
    float out_w, out_h, view_x, view_y;
    float view_w, view_h, filter, scan;
    float curve, mask, vignette, ovl_on;
    float bloom, art_on, art_alpha, side_on;
    float art_x, art_y, art_w, art_h;
} CBPARAMS;

static const char g_hlsl[] =
"Texture2D<float> tIdx : register(t0);\n"
"Texture2D<float4> tPal : register(t1);\n"
"Texture2D<float4> tOvl : register(t2);\n"
"Texture2D<float4> tArt : register(t3);\n"
"Texture2D<float4> tSide : register(t4);\n"
"SamplerState sLin : register(s0);\n"
"cbuffer P : register(b0) { float2 outSize; float2 viewPos; float2 viewSize; float filt; float scan;\n"
"                           float curve; float mask; float vign; float ovlOn; float bloom; float artOn; float artAlpha; float sideOn;\n"
"                           float2 artPos; float2 artSize; };\n"
"void VS(uint id : SV_VertexID, out float4 pos : SV_Position) {\n"
"  float2 uv = float2((id << 1) & 2, id & 2); pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
"float3 px(int2 p) { p = clamp(p, int2(0,0), int2(319,199)); float i = tIdx.Load(int3(p, 0));\n"
"  return tPal.Load(int3(int(i * 255.0 + 0.5), 0, 0)).rgb; }\n"
/* campionamento: nitido = punto; morbido = bilineare "sharp" (bordo morbido largo ~1 pixel di uscita) */
"float3 sampleSrc(float2 uv, float soft) {\n"
"  float2 sp = uv * float2(320, 200) - 0.5; float2 f = frac(sp); int2 i = int2(floor(sp));\n"
"  if (soft < 0.5) return px(int2(floor(uv * float2(320, 200))));\n"
"  float2 scale = viewSize / float2(320, 200); f = saturate((f - 0.5) * scale + 0.5);\n"
"  float3 a = lerp(px(i), px(i + int2(1,0)), f.x), b = lerp(px(i + int2(0,1)), px(i + int2(1,1)), f.x);\n"
"  return lerp(a, b, f.y); }\n"
"float2 warp(float2 uv, float k) { float2 c = uv * 2 - 1; c *= 1 + k * float2(c.y * c.y * 0.25, c.x * c.x * 0.35); return c * 0.5 + 0.5; }\n"
"float4 PS(float4 pos : SV_Position) : SV_Target {\n"
"  float2 uv0 = (pos.xy - viewPos) / viewSize; float2 uv = uv0;\n"
"  float3 col = 0;\n"
"  float4 art = 0; if (artOn > 0) { float2 ua = (pos.xy - artPos) / artSize; if (all(ua >= 0) && all(ua <= 1)) art = tArt.Sample(sLin, ua); }\n"
"  bool inside = all(uv0 >= 0) && all(uv0 <= 1);\n"
"  bool crt = filt > 2.5;\n"
"  if (crt) uv = warp(uv0, curve);\n"
"  if (all(uv >= 0) && all(uv <= 1)) {\n"
"    col = sampleSrc(uv, filt > 0.5 ? 1 : 0);\n"
"    if (filt > 1.5) {\n"                 /* scanline: intensita' sulla riga sorgente */
"      float y = frac(uv.y * 200.0);\n"
"      float beam = crt ? exp(-pow((y - 0.5) * 2.2, 2) * 2.5) : (y < 0.5 ? 1.0 : 0.0);\n"
"      float lum = dot(col, float3(0.3, 0.59, 0.11));\n"
"      float w = lerp(1.0, beam, scan * (crt ? (1.0 - 0.35 * lum) : 1.0));\n"
"      col *= crt ? w * (1.0 + 0.30 * scan) : w;\n"
"    }\n"
"    if (crt) {\n"
"      if (mask > 0) { int m = int(pos.x) % 3; float3 mk = m == 0 ? float3(1, 0.7, 0.7) : m == 1 ? float3(0.7, 1, 0.7) : float3(0.7, 0.7, 1);\n"
"        col *= lerp(float3(1,1,1), mk * 1.18, mask); }\n"
"      if (bloom > 0) { float2 d = 1.0 / float2(320, 200);\n"
"        float3 g = sampleSrc(uv + float2(d.x, 0), 1) + sampleSrc(uv - float2(d.x, 0), 1) + sampleSrc(uv + float2(0, d.y), 1) + sampleSrc(uv - float2(0, d.y), 1);\n"
"        col += g * 0.25 * bloom * 0.18; }\n"
"      float2 v = uv * (1 - uv); float vg = pow(saturate(v.x * v.y * 18.0), vign);\n"
"      float2 e = smoothstep(0, 0.004 * (1 + curve * 4), uv) * smoothstep(0, 0.004 * (1 + curve * 4), 1 - uv);\n"
"      col *= vg * e.x * e.y;\n"
"    }\n"
"  }\n"
"  if (artOn > 0) { if (!inside) col = art.rgb * art.a; else if (artAlpha > 0) col = lerp(col, art.rgb, art.a); }\n"
"  if (sideOn > 0 && !inside) { float4 s = tSide.Load(int3(int2(pos.xy), 0)); col = lerp(col, s.rgb, s.a); }\n"
"  if (ovlOn > 0 && inside) { float4 o = tOvl.Sample(sLin, uv0); col = lerp(col, o.rgb, o.a); }\n"
"  return float4(col, 1);\n"
"}\n";

typedef HRESULT (WINAPI *D3DCompile_t)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
typedef HRESULT (WINAPI *D3D11CreateDeviceAndSwapChain_t)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *, UINT, UINT,
    const DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);

static int d3d_make_rtv(void)
{
    ID3D11Texture2D *bb = NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(g_swap, 0, &IID_ID3D11Texture2D, (void **)&bb))) return 0;
    HRESULT hr = ID3D11Device_CreateRenderTargetView(g_dev, (ID3D11Resource *)bb, NULL, &g_rtv);
    D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc(bb, &d); g_bb_w = d.Width; g_bb_h = d.Height;
    ID3D11Texture2D_Release(bb);
    return SUCCEEDED(hr);
}

static ID3D11Texture2D *d3d_tex(int w, int h, DXGI_FORMAT fmt, ID3D11ShaderResourceView **srv)
{
    D3D11_TEXTURE2D_DESC d = {0};
    d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = fmt; d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Texture2D *t = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(g_dev, &d, NULL, &t))) return NULL;
    if (FAILED(ID3D11Device_CreateShaderResourceView(g_dev, (ID3D11Resource *)t, NULL, srv))) return NULL;
    return t;
}

static int d3d_init(HWND hwnd)
{
    if (getenv("SF2T_GDI")) { lg("video: GDI forzato (SF2T_GDI)"); return 0; }
    HMODULE md = LoadLibraryA("d3d11.dll");
    HMODULE mc = LoadLibraryA("d3dcompiler_47.dll");
    if (!mc) mc = LoadLibraryA("d3dcompiler_43.dll");
    if (!md || !mc) { lg("video: d3d11/d3dcompiler non disponibili -> GDI"); return 0; }
    D3D11CreateDeviceAndSwapChain_t create = (D3D11CreateDeviceAndSwapChain_t)GetProcAddress(md, "D3D11CreateDeviceAndSwapChain");
    D3DCompile_t compile = (D3DCompile_t)GetProcAddress(mc, "D3DCompile");
    if (!create || !compile) return 0;
    DXGI_SWAP_CHAIN_DESC sd = {0};
    sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl;
    HRESULT hr = create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &fl, &g_ctx);
    if (FAILED(hr)) hr = create(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &fl, &g_ctx);
    if (FAILED(hr)) { lg("video: creazione dispositivo D3D11 fallita (0x%lx) -> GDI", hr); return 0; }
    /* Alt+Invio lo gestiamo noi (schermo intero senza bordi) */
    IDXGIFactory *fac = NULL;
    if (SUCCEEDED(IDXGISwapChain_GetParent(g_swap, &IID_IDXGIFactory, (void **)&fac))) { IDXGIFactory_MakeWindowAssociation(fac, hwnd, DXGI_MWA_NO_ALT_ENTER); IDXGIFactory_Release(fac); }
    if (!d3d_make_rtv()) return 0;
    ID3DBlob *vsb = NULL, *psb = NULL, *err = NULL;
    if (FAILED(compile(g_hlsl, sizeof g_hlsl - 1, "ssf2t", NULL, NULL, "VS", "vs_4_0", 0, 0, &vsb, &err)) ||
        FAILED(compile(g_hlsl, sizeof g_hlsl - 1, "ssf2t", NULL, NULL, "PS", "ps_4_0", 0, 0, &psb, &err))) {
        lg("video: errore shader: %s", err ? (char *)ID3D10Blob_GetBufferPointer(err) : "?"); return 0;
    }
    ID3D11Device_CreateVertexShader(g_dev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &g_vs);
    ID3D11Device_CreatePixelShader(g_dev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &g_ps);
    g_t_idx = d3d_tex(320, 200, DXGI_FORMAT_R8_UNORM, &g_s_idx);
    g_t_pal = d3d_tex(256, 1, DXGI_FORMAT_R8G8B8A8_UNORM, &g_s_pal);
    g_t_ovl = d3d_tex(OVL_W, OVL_H, DXGI_FORMAT_R8G8B8A8_UNORM, &g_s_ovl);
    D3D11_BUFFER_DESC bd = {0};
    bd.ByteWidth = sizeof(CBPARAMS); bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Device_CreateBuffer(g_dev, &bd, NULL, &g_cb);
    D3D11_SAMPLER_DESC smp = {0};
    smp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; smp.MaxLOD = D3D11_FLOAT32_MAX;
    ID3D11Device_CreateSamplerState(g_dev, &smp, &g_samp_lin);
    if (!g_vs || !g_ps || !g_t_idx || !g_t_pal || !g_t_ovl || !g_cb || !g_samp_lin) { lg("video: risorse D3D11 non create -> GDI"); return 0; }
    lg("video: Direct3D 11 attivo (livello 0x%x)", fl);
    return 1;
}

static void d3d_upload(ID3D11Texture2D *t, const void *src, int rowbytes, int rows)
{
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(g_ctx, (ID3D11Resource *)t, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    for (int y = 0; y < rows; y++) memcpy((uint8_t *)m.pData + y * m.RowPitch, (const uint8_t *)src + y * rowbytes, rowbytes);
    ID3D11DeviceContext_Unmap(g_ctx, (ID3D11Resource *)t, 0);
}

static int g_game_size = 100;   /* dimensione dell'immagine di gioco in %, utile con le cornici */
static int g_art_fit;           /* 0 = riempi (ritaglia), 1 = adatta (bande nere) */
/* rettangolo dell'immagine nella finestra, secondo la modalita' di scaling */
static void view_rect(int ww, int wh, int mode, int *x, int *y, int *w, int *h)
{
    int vw, vh;
    if (mode == 2) { vw = ww * g_game_size / 100; vh = wh * g_game_size / 100; *w = vw; *h = vh; *x = (ww - vw) / 2; *y = (wh - vh) / 2; return; }
    double ar = 4.0 / 3.0;
    if (mode == 1) {                         /* multipli interi: 320k x 240k (4:3, pixel orizzontali identici) */
        int k = 1; while (320 * (k + 1) <= ww && 240 * (k + 1) <= wh) k++;
        vw = 320 * k; vh = 240 * k;
        if (vw > ww || vh > wh) { vw = ww; vh = wh; }
    } else {                                                                 /* 4:3 */
        if ((double)ww / wh > ar) { vh = wh; vw = (int)(wh * ar + 0.5); } else { vw = ww; vh = (int)(ww / ar + 0.5); }
    }
    vw = vw * g_game_size / 100; vh = vh * g_game_size / 100;
    *w = vw; *h = vh; *x = (ww - vw) / 2; *y = (wh - vh) / 2;
}

static void d3d_resize(void)
{
    RECT rc; GetClientRect(g_hwnd, &rc);
    int w = rc.right > 0 ? rc.right : 1, h = rc.bottom > 0 ? rc.bottom : 1;
    if (w == g_bb_w && h == g_bb_h) return;
    ID3D11DeviceContext_OMSetRenderTargets(g_ctx, 0, NULL, NULL);
    if (g_rtv) { ID3D11RenderTargetView_Release(g_rtv); g_rtv = NULL; }
    IDXGISwapChain_ResizeBuffers(g_swap, 0, w, h, DXGI_FORMAT_UNKNOWN, 0);
    d3d_make_rtv();
}

struct VIDCFG { int scale, filter, scan, curve, mask, vignette, bloom; };
static struct VIDCFG g_vid = { 0, 0, 60, 30, 1, 1, 1 };

static void panels_update(int vx, int vy, int vw, int vh);
static int g_side_on;
static ID3D11ShaderResourceView *g_s_side;
static void d3d_present(const uint8_t *vga, const uint8_t *pal6, int ovl_on, int vsync)
{
    d3d_resize();
    uint8_t pal[256 * 4];
    for (int i = 0; i < 256; i++) {
        pal[i * 4 + 0] = (pal6[i * 3 + 0] & 63) * 255 / 63; pal[i * 4 + 1] = (pal6[i * 3 + 1] & 63) * 255 / 63;
        pal[i * 4 + 2] = (pal6[i * 3 + 2] & 63) * 255 / 63; pal[i * 4 + 3] = 255;
    }
    d3d_upload(g_t_idx, vga, 320, 200);
    d3d_upload(g_t_pal, pal, 1024, 1);
    if (ovl_on && InterlockedExchange(&g_ovl_dirty, 0)) d3d_upload(g_t_ovl, g_ovl, OVL_W * 4, OVL_H);
    int vx, vy, vw, vh; view_rect(g_bb_w, g_bb_h, g_vid.scale, &vx, &vy, &vw, &vh);
    panels_update(vx, vy, vw, vh);
    CBPARAMS p = {0};
    p.side_on = g_side_on && g_s_side ? 1.0f : 0.0f;
    p.out_w = (float)g_bb_w; p.out_h = (float)g_bb_h; p.view_x = (float)vx; p.view_y = (float)vy; p.view_w = (float)vw; p.view_h = (float)vh;
    p.filter = (float)g_vid.filter; p.scan = g_vid.scan / 100.0f; p.curve = g_vid.curve / 100.0f * 0.6f;
    p.mask = g_vid.mask ? 0.35f : 0.0f; p.vignette = g_vid.vignette ? 0.35f : 0.0f; p.ovl_on = ovl_on ? 1.0f : 0.0f;
    p.bloom = g_vid.bloom ? 1.0f : 0.0f;
    if (g_s_art && g_art_w > 0) {
        double sx = (double)g_bb_w / g_art_w, sy = (double)g_bb_h / g_art_h;
        double k = g_art_fit ? (sx < sy ? sx : sy) : (sx > sy ? sx : sy);
        p.art_w = (float)(g_art_w * k); p.art_h = (float)(g_art_h * k);
        p.art_x = (g_bb_w - p.art_w) / 2; p.art_y = (g_bb_h - p.art_h) / 2;
        p.art_on = 1; p.art_alpha = g_art_alpha ? 1.0f : 0.0f;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ID3D11DeviceContext_Map(g_ctx, (ID3D11Resource *)g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &p, sizeof p); ID3D11DeviceContext_Unmap(g_ctx, (ID3D11Resource *)g_cb, 0); }
    D3D11_VIEWPORT v = { 0, 0, (float)g_bb_w, (float)g_bb_h, 0, 1 };
    ID3D11DeviceContext_RSSetViewports(g_ctx, 1, &v);
    ID3D11DeviceContext_OMSetRenderTargets(g_ctx, 1, &g_rtv, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(g_ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_IASetInputLayout(g_ctx, NULL);
    ID3D11DeviceContext_VSSetShader(g_ctx, g_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(g_ctx, g_ps, NULL, 0);
    ID3D11ShaderResourceView *srv[5] = { g_s_idx, g_s_pal, g_s_ovl, g_s_art, g_s_side };
    ID3D11DeviceContext_PSSetShaderResources(g_ctx, 0, 5, srv);
    ID3D11DeviceContext_PSSetSamplers(g_ctx, 0, 1, &g_samp_lin);
    ID3D11DeviceContext_PSSetConstantBuffers(g_ctx, 0, 1, &g_cb);
    ID3D11DeviceContext_Draw(g_ctx, 3, 0);
    IDXGISwapChain_Present(g_swap, vsync ? 1 : 0, 0);
}

/* cattura dell'immagine finale (con filtri) in BMP 24 bit */
static void d3d_capture(const char *path)
{
    ID3D11Texture2D *bb = NULL, *st = NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(g_swap, 0, &IID_ID3D11Texture2D, (void **)&bb))) return;
    D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc(bb, &d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    if (SUCCEEDED(ID3D11Device_CreateTexture2D(g_dev, &d, NULL, &st))) {
        ID3D11DeviceContext_CopyResource(g_ctx, (ID3D11Resource *)st, (ID3D11Resource *)bb);
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ID3D11DeviceContext_Map(g_ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
            FILE *f = fopen(path, "wb");
            if (f) {
                int rb = d.Width * 3, pad = (4 - rb % 4) % 4;
                BITMAPFILEHEADER fh = {0}; BITMAPINFOHEADER ih = {0};
                fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (rb + pad) * d.Height;
                ih.biSize = sizeof ih; ih.biWidth = d.Width; ih.biHeight = -(int)d.Height; ih.biPlanes = 1; ih.biBitCount = 24;
                fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
                uint8_t *row = malloc(rb + pad); memset(row, 0, rb + pad);
                for (UINT y = 0; y < d.Height; y++) {
                    uint8_t *s = (uint8_t *)m.pData + y * m.RowPitch;
                    for (UINT x = 0; x < d.Width; x++) { row[x * 3] = s[x * 4 + 2]; row[x * 3 + 1] = s[x * 4 + 1]; row[x * 3 + 2] = s[x * 4]; }
                    fwrite(row, 1, rb + pad, f);
                }
                free(row); fclose(f);
            }
            ID3D11DeviceContext_Unmap(g_ctx, (ID3D11Resource *)st, 0);
        }
        ID3D11Texture2D_Release(st);
    }
    ID3D11Texture2D_Release(bb);
}
