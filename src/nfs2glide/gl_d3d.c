/*
 * nfs2glide.dll (ultnfs2se) - Direct3D 11 backend. Ported from jayyanz's
 * ultnbalive98 glide2x (NBA Live 98) on 30 Oct 2026; NBA-only parts removed.
 *
 * Two colour render targets (Glide front and back buffer) and one depth
 * buffer at the internal resolution (the largest 4:3 area of the output),
 * drawn with one uber-shader that implements Glide's colour/alpha/texture
 * combine, alpha test, chroma key and 16-bit depth semantics. Paletted
 * textures stay 8-bit and are looked up in the shader from a palette atlas, so
 * a palette change never forces a texture rebuild or a new draw call.
 *
 * The linear frame buffer is a CPU copy of each colour buffer at 640x480
 * RGB565: writes are uploaded once on unlock, reads come from the copy and
 * only fall back to a GPU readback when the GPU has newer content.
 *
 * Presentation: the window is made borderless and fills its monitor; the 4:3
 * image is scaled into the centre. Frame pacing defaults to the 60 Hz the game
 * asks for in grSstWinOpen, independent of the monitor's refresh rate.
 */
#include "gl_internal.h"
#include "../menu_settings.h"
#include "gl_shaders.h"
#include "crt_hyllian.h"
#include <d3dcompiler.h>
#include <dwmapi.h>
#include <dxgi1_5.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>

static ID3D11Device *dev;
static ID3D11DeviceContext *ctx;
static IDXGISwapChain *sc;
static ID3D11RenderTargetView *bb_rtv;
static ID3D11Texture2D *bb_tex;

static ID3D11Texture2D *rt_tex[2];
static ID3D11RenderTargetView *rt_rtv[2];
static ID3D11ShaderResourceView *rt_srv[2];
static ID3D11Texture2D *ds_tex;
static ID3D11DepthStencilView *ds_dsv;
static int front_idx;                  /* which rt_* is the Glide front buffer */

static ID3D11VertexShader *vs_main, *vs_full;
static ID3D11PixelShader *ps_main, *ps_clear, *ps_lfb, *ps_readback, *ps_present, *ps_overlay, *ps_mirror;
static ID3D11PixelShader *ps_crt;           /* CRT=1 (crt_hyllian.h); NULL if it did not compile */
static ID3D11VertexShader *vs_crt;
static ID3D11Buffer *cb_crt;
static ID3D11InputLayout *layout;
static ID3D11Buffer *vb, *cb_main, *cb_util;
static ID3D11RasterizerState *rs;
static ID3D11SamplerState *smp_point, *smp_linear;
static ID3D11DepthStencilState *ds_clear, *ds_off;
static ID3D11BlendState *bs_off;
static ID3D11BlendState *util_bs;   /* blend state for util_pass (overlay), NULL = off */

/* LFB upload / readback */
static ID3D11Texture2D *lfb_tex;
static ID3D11ShaderResourceView *lfb_srv;
static ID3D11Texture2D *rb_tex, *rb_staging;
static ID3D11RenderTargetView *rb_rtv;

/* palette atlas */
#define PAL_ROWS 1024
static ID3D11Texture2D *pal_tex;
static ID3D11ShaderResourceView *pal_srv;
static struct { uint64_t hash; int used; } pal_map[PAL_ROWS];
static int pal_next;

/* batch */
#define VB_VERTS 65536
static GVtx pend[VB_VERTS];
static int npend;
static int vb_pos;
static int batch_target = -1;          /* 0 front / 1 back for the pending batch */

/* state object caches */
#define MAX_STATES 64
static struct { uint32_t key; ID3D11BlendState *s; } blend_cache[MAX_STATES];
static int nblend;
static struct { uint32_t key; ID3D11DepthStencilState *s; } depth_cache[MAX_STATES];
static int ndepth;
static struct { uint32_t key; ID3D11SamplerState *s; } samp_cache[MAX_STATES];
static int nsamp;

/* textures */
static TexEntry **tex_list;
static int tex_count, tex_cap;
static uint32_t tex_clock;

static uint32_t present_count;

#define REL(x) do { if (x) { IUnknown_Release((IUnknown *)(x)); (x) = NULL; } } while (0)

/* ------------------------------------------------------------------------- */
/* shaders                                                                   */
/* ------------------------------------------------------------------------- */
static pD3DCompile p_compile;

static ID3DBlob *compile(const char *src, const char *entry, const char *target)
{
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr;
    if (!p_compile) {
        HMODULE m = LoadLibraryA("d3dcompiler_47.dll");
        if (!m) m = LoadLibraryA("d3dcompiler_43.dll");
        if (m) p_compile = (pD3DCompile)GetProcAddress(m, "D3DCompile");
        if (!p_compile) { glog("ERROR: no d3dcompiler_47.dll / d3dcompiler_43.dll"); return NULL; }
    }
    hr = p_compile(src, strlen(src), entry, NULL, NULL, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
    if (FAILED(hr)) {
        glog("ERROR: shader %s failed to compile (0x%08lx): %s", entry, (unsigned long)hr,
             err ? (const char *)ID3D10Blob_GetBufferPointer(err) : "?");
        REL(err);
        return NULL;
    }
    REL(err);
    return code;
}

/* the CRT filter: its own file and constant buffer (CRT=1, or the debug key); CRT off if it fails */
static int crt_create(void)
{
    D3D11_BUFFER_DESC bd;
    ID3D10Blob *b;
    if (ps_crt) return 1;
    if ((b = compile(k_hlsl_crt, "vs_full", "vs_4_0"))) {
        ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &vs_crt); REL(b);
    }
    if ((b = compile(k_hlsl_crt, "ps_crt", "ps_4_0"))) {
        ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &ps_crt); REL(b);
    }
    memset(&bd, 0, sizeof bd);
    bd.ByteWidth = 64; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Device_CreateBuffer(dev, &bd, NULL, &cb_crt);
    if (!ps_crt || !vs_crt || !cb_crt) { glog("CRT filter: shader not available, CRT off"); REL(ps_crt); REL(vs_crt); REL(cb_crt); G.cfg_crt = 0; return 0; }
    return 1;
}

static int create_shaders(void)
{
    ID3DBlob *b;
    static const D3D11_INPUT_ELEMENT_DESC el[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 2, DXGI_FORMAT_R32G32_FLOAT, 0, 64, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 72, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (!(b = compile(k_hlsl_main, "vs_main", "vs_4_0"))) return 0;
    ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &vs_main);
    ID3D11Device_CreateInputLayout(dev, el, (UINT)(sizeof el / sizeof el[0]), ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), &layout);
    REL(b);
    if (!(b = compile(k_hlsl_main, "ps_main", "ps_4_0"))) return 0;
    ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &ps_main);
    REL(b);
#define UTIL(entry, target, kind, out) \
    if (!(b = compile(k_hlsl_util, entry, target))) return 0; \
    ID3D11Device_Create##kind##Shader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, out); REL(b);
    UTIL("vs_full", "vs_4_0", Vertex, &vs_full);
    UTIL("ps_clear", "ps_4_0", Pixel, &ps_clear);
    UTIL("ps_lfb", "ps_4_0", Pixel, &ps_lfb);
    UTIL("ps_readback", "ps_4_0", Pixel, &ps_readback);
    UTIL("ps_present", "ps_4_0", Pixel, &ps_present);
    UTIL("ps_overlay", "ps_4_0", Pixel, &ps_overlay);
    UTIL("ps_mirror", "ps_4_0", Pixel, &ps_mirror);
#undef UTIL
    if (G.cfg_crt) crt_create();
    if (!layout) glog("ERROR: input layout not created");
    return vs_main && ps_main && layout && vs_full && ps_clear && ps_lfb && ps_readback && ps_present;
}

/* ------------------------------------------------------------------------- */
/* resources                                                                 */
/* ------------------------------------------------------------------------- */
static void make_tex2d(int w, int h, DXGI_FORMAT fmt, UINT bind, D3D11_USAGE usage, UINT cpu,
                       ID3D11Texture2D **t, ID3D11ShaderResourceView **srv, ID3D11RenderTargetView **rtv)
{
    D3D11_TEXTURE2D_DESC d;
    memset(&d, 0, sizeof d);
    d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = fmt;
    d.SampleDesc.Count = 1; d.Usage = usage; d.BindFlags = bind; d.CPUAccessFlags = cpu;
    ID3D11Device_CreateTexture2D(dev, &d, NULL, t);
    if (*t && srv) ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)*t, NULL, srv);
    if (*t && rtv) ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)*t, NULL, rtv);
}

static void create_resources(void)
{
    D3D11_BUFFER_DESC bd;
    D3D11_RASTERIZER_DESC rd;
    D3D11_SAMPLER_DESC sd;
    D3D11_DEPTH_STENCIL_DESC dd;
    D3D11_BLEND_DESC bld;
    D3D11_TEXTURE2D_DESC td;
    int i;

    for (i = 0; i < 2; i++)
        make_tex2d(G.rt_w, G.rt_h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
                   D3D11_USAGE_DEFAULT, 0, &rt_tex[i], &rt_srv[i], &rt_rtv[i]);
    memset(&td, 0, sizeof td);
    td.Width = G.rt_w; td.Height = G.rt_h; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_D32_FLOAT; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ID3D11Device_CreateTexture2D(dev, &td, NULL, &ds_tex);
    ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)ds_tex, NULL, &ds_dsv);

    make_tex2d(FB_W, FB_H, DXGI_FORMAT_R16_UINT, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DYNAMIC,
               D3D11_CPU_ACCESS_WRITE, &lfb_tex, &lfb_srv, NULL);
    make_tex2d(FB_W, FB_H, DXGI_FORMAT_R16_UINT, D3D11_BIND_RENDER_TARGET, D3D11_USAGE_DEFAULT, 0,
               &rb_tex, NULL, &rb_rtv);
    make_tex2d(FB_W, FB_H, DXGI_FORMAT_R16_UINT, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ,
               &rb_staging, NULL, NULL);
    make_tex2d(256, PAL_ROWS, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0,
               &pal_tex, &pal_srv, NULL);
    memset(pal_map, 0, sizeof pal_map);
    pal_next = 0;

    memset(&bd, 0, sizeof bd);
    bd.ByteWidth = sizeof(GVtx) * VB_VERTS; bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Device_CreateBuffer(dev, &bd, NULL, &vb);
    bd.ByteWidth = (sizeof(GCB) + 15) & ~15u; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ID3D11Device_CreateBuffer(dev, &bd, NULL, &cb_main);
    bd.ByteWidth = 48;
    ID3D11Device_CreateBuffer(dev, &bd, NULL, &cb_util);
    vb_pos = 0;

    memset(&rd, 0, sizeof rd);
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.ScissorEnable = TRUE; rd.DepthClipEnable = FALSE;
    ID3D11Device_CreateRasterizerState(dev, &rd, &rs);

    memset(&sd, 0, sizeof sd);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX; sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    ID3D11Device_CreateSamplerState(dev, &sd, &smp_point);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    ID3D11Device_CreateSamplerState(dev, &sd, &smp_linear);

    memset(&dd, 0, sizeof dd);
    dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
    ID3D11Device_CreateDepthStencilState(dev, &dd, &ds_clear);
    dd.DepthEnable = FALSE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    ID3D11Device_CreateDepthStencilState(dev, &dd, &ds_off);

    memset(&bld, 0, sizeof bld);
    bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ID3D11Device_CreateBlendState(dev, &bld, &bs_off);
}

/* ------------------------------------------------------------------------- */
/* window and device                                                         */
/* ------------------------------------------------------------------------- */
static void fit43(int w, int h, int *ow, int *oh)
{
    if (w * 3 >= h * 4) { *oh = h; *ow = h * 4 / 3; }
    else { *ow = w; *oh = w * 3 / 4; }
}

/* where the 4:3 image goes inside the current output (pillarbox/letterbox) */
static void picture_area(int ow, int oh, int *x, int *y, int *w, int *h);
static void compute_view(void)
{
    int px, py, pw, ph;
    picture_area(G.out_w, G.out_h, &px, &py, &pw, &ph);
    fit43(pw, ph, &G.view_w, &G.view_h);
    G.view_x = px + (pw - G.view_w) / 2;
    G.view_y = py + (ph - G.view_h) / 2;
}

/* internal render size: the 4:3 part of the client area as it is now (Width x Height in a window).
 * Widescreen (on by default): an output wider than 4:3 is rendered at its own size and shape. */
/* Debug builds, for testing (jayyanz, 26 Nov 2026): Page Up steps the picture through screen shapes
 * without restarting: the window's own, then 16:10, 16:9, 21:9, 32:9 and 4:3, each drawn as large as
 * fits in the window with black bars round it. Normal builds always use the window's own shape. */
static const int test_asp[][2] = { { 0, 0 }, { 16, 10 }, { 16, 9 }, { 64, 27 }, { 32, 9 }, { 4, 3 } };   /* 21:9 as 2560x1080 */
#if NFS2_DEBUG
static const char *const test_asp_name[] = { "the window's own", "16:10", "16:9", "21:9", "32:9", "4:3" };
#endif
static int test_asp_i;

/* the area of the output the picture uses: all of it, or the test shape centred in it */
static void picture_area(int ow, int oh, int *x, int *y, int *w, int *h)
{
    int an = test_asp[test_asp_i][0], ad = test_asp[test_asp_i][1];
    *x = 0; *y = 0; *w = ow; *h = oh;
    if (!an) return;
    if ((long long)ow * ad > (long long)oh * an) { *w = (int)(((long long)oh * an + ad / 2) / ad); *x = (ow - *w) / 2; }
    else { *h = (int)(((long long)ow * ad + an / 2) / an); *y = (oh - *h) / 2; }
}

/* the internal height asked for: RenderHeight, or 480 for the CRT filter when RenderHeight is not set */
static int render_height(void)
{
    if (G.cfg_render_h > 0) return G.cfg_render_h;
    return G.cfg_crt ? FB_H : 0;
}

static void compute_layout(void)
{
    int px, py, pw, ph;
    int w, h;
    picture_area(G.out_w, G.out_h, &px, &py, &pw, &ph);
    w = pw; h = ph;     /* the client area as it is now (Width x Height in a window), so Alt+Enter re-lays it out */
    G.wide = G.cfg_wide && w * 3 > h * 4 && h >= FB_H;
    if (G.wide) { G.rt_w = w; G.rt_h = h; }
    else {
        fit43(w, h, &G.rt_w, &G.rt_h);
        if (G.rt_w < FB_W) { G.rt_w = FB_W; G.rt_h = FB_H; }
    }
    /* RenderHeight (Release 7): draw at fewer lines than the screen, same shape, scaled up at present;
     * 480 is the game's own resolution. 0 (the default) or the screen's height or more: the screen's size */
    {
        int rh = render_height();
        if (rh >= FB_H && rh < G.rt_h) {
            G.rt_w = (int)(((long long)G.rt_w * rh + G.rt_h / 2) / G.rt_h);
            G.rt_h = rh;
        }
    }
    G.sx = (float)G.rt_w / FB_W;
    G.sy = (float)G.rt_h / FB_H;
    G.box_w = G.wide ? G.rt_h * 4 / 3 : G.rt_w;
    G.box_x = (G.rt_w - G.box_w) / 2;
    G.box_k = (float)G.box_w / G.rt_w;
    G.box_off = G.box_x / G.sx;
    G.ck_s = G.wide ? 1.0f / G.box_k : 1.0f;
    /* CockpitRaise: up to the art's horizon (y 200, the cockpit view centre) at its 4:3 height */
    G.ck_oy = -(float)G.cfg_ck_raise / 100.0f * 200.0f * (G.ck_s - 1.0f);
    compute_view();
}

/* Glide x (pixels of the 640 wide screen) -> render pixels, for clip windows and LFB rectangles:
 * in the main view across the whole width, otherwise in the centred 4:3 box */
static float rx(int x, int boxed)
{
    return boxed && G.wide ? G.box_x + x * (float)G.box_w / FB_W : x * G.sx;
}

/* the current clip window in render pixels, for the current layer (main view: whole width; HUD, map
 * and mirror: anchored and sized as their pictures are; anything else: the 4:3 box) */
static void clip_rect(D3D11_RECT *r)
{
    int full = G.clip[0] <= 0 && G.clip[1] <= 0 && G.clip[2] >= FB_W && G.clip[3] >= FB_H;
    if (hud_active() && full) {         /* HUD pieces may sit outside the 4:3 box (corners) */
        r->left = 0; r->top = 0; r->right = G.rt_w; r->bottom = G.rt_h;
        return;
    }
    if (ck_active() || (G.layer == 1 && G.ck_main && G.wide)) {   /* cockpit (or the view behind it): dropped down */
        float t = (G.ck_oy + G.clip[1] * G.ck_s) * G.sy, b = (G.ck_oy + G.clip[3] * G.ck_s) * G.sy;
        r->left = (LONG)floorf(rx(G.clip[0], 0) + 0.5f);
        r->right = (LONG)floorf(rx(G.clip[2], 0) + 0.5f);
        r->top = (LONG)floorf(t + 0.5f); r->bottom = (LONG)floorf(b + 0.5f);
        if (r->top < 0) r->top = 0;
        if (r->bottom > G.rt_h) r->bottom = G.rt_h;
        if (r->bottom < r->top) r->bottom = r->top;
        return;
    }
    if (hud_active() && G.clip[0] <= 0 && G.clip[2] >= FB_W) {   /* a full-width band (a player's half) */
        r->left = 0; r->right = G.rt_w;
        r->top = (LONG)floorf(G.clip[1] * G.sy + 0.5f); r->bottom = (LONG)floorf(G.clip[3] * G.sy + 0.5f);
        return;
    }
    if (hud_active()) {
        HudAnchor a;
        hud_anchor_for((G.clip[0] + G.clip[2]) * 0.5f, (G.clip[1] + G.clip[3]) * 0.5f, &a);
        r->left = (LONG)floorf(hud_map_x(&a, (float)G.clip[0]) * G.sx + 0.5f);
        r->right = (LONG)floorf(hud_map_x(&a, (float)G.clip[2]) * G.sx + 0.5f);
        r->top = (LONG)floorf(hud_map_y(&a, (float)G.clip[1]) * G.sy + 0.5f);
        r->bottom = (LONG)floorf(hud_map_y(&a, (float)G.clip[3]) * G.sy + 0.5f);
        return;
    }
    r->left = (LONG)floorf(rx(G.clip[0], G.layer != 1) + 0.5f);
    r->top = (LONG)floorf(G.clip[1] * G.sy + 0.5f);
    r->right = (LONG)floorf(rx(G.clip[2], G.layer != 1) + 0.5f);
    r->bottom = (LONG)floorf(G.clip[3] * G.sy + 0.5f);
}

/* follow the window's real client size (the game or the window manager may resize it) */
static void resize_targets(void);

static void track_client_size(void)
{
    RECT r;
    int w, h;
    if (!sc || !GetClientRect(G.hwnd, &r)) return;
    w = r.right - r.left; h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || (w == G.out_w && h == G.out_h)) return;
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 0, NULL, NULL);
    REL(bb_rtv);
    REL(bb_tex);
    if (FAILED(IDXGISwapChain_ResizeBuffers(sc, 0, w, h, DXGI_FORMAT_UNKNOWN, G.tearing_ok ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0))) {
        glog("ResizeBuffers(%d x %d) failed", w, h);
    } else {
        G.out_w = w; G.out_h = h;
    }
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb_tex);
    ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb_tex, NULL, &bb_rtv);
    compute_view();
    if (G.cfg_wide) resize_targets();   /* widescreen: the render target follows the window's shape */
    glog("window is now %dx%d, image %dx%d at %d,%d", G.out_w, G.out_h, G.view_w, G.view_h, G.view_x, G.view_y);
}

static void front_flush_start(void);
static void front_flush_stop(void);

/* Frame pacing and vsync (VSync in nfs2glide.ini).
 * VSync=1 (the default, as v6): 60 Hz screens are paced by vsync; 120, 180, 240 Hz show each game frame
 * for 2, 3 or 4 refreshes; other rates (75, 144, 165 Hz) use our own pacing to the frame limit, then
 * the next refresh, so no tearing.
 * VSync=0: our own pacing only, presented at once (tearing allowed when Windows offers it).
 * VSync=2, variable refresh (G-Sync, FreeSync): our own pacing, presented at once, so a variable refresh
 * screen shows each frame as it comes; needs tearing allowed (the flip model's way to variable refresh in
 * a borderless window). Without it, falls back to VSync=1's rules. */
static void choose_sync(HMONITOR mon)
{
    MONITORINFOEXA mi;
    DEVMODEA dm;
    int hz = 0, n;
    mi.cbSize = sizeof mi;
    memset(&dm, 0, sizeof dm);
    dm.dmSize = sizeof dm;
    if (GetMonitorInfoA(mon, (MONITORINFO *)&mi) && EnumDisplaySettingsA(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm))
        hz = (int)dm.dmDisplayFrequency;
    G.display_hz = hz;
    G.sync_interval = 0;
    G.own_pacing = 1;
    if (G.cfg_vsync == 2 && !G.tearing_ok) {
        glog("variable refresh asked for (VSync=2) but this PC does not allow tearing presents: vsync on instead");
        G.cfg_vsync = 1;
    }
    if (G.cfg_vsync == 1) {
        n = (hz + 30) / 60;                          /* nearest multiple of 60 Hz */
        if (G.cfg_fps_limit == 60 && n >= 1 && n <= 4 && hz >= n * 60 - 1 && hz <= n * 60 + 1) {
            G.sync_interval = n;
            G.own_pacing = 0;
        } else {
            G.sync_interval = 1;
        }
    }
    if (G.cfg_vsync == 2)
        glog("display %d Hz: variable refresh (VSync=2), own pacing to %d frames a second, each frame shown as it comes",
             hz, G.cfg_fps_limit);
    else
        glog("display %d Hz: %s", hz, G.cfg_vsync == 0 ? (G.tearing_ok ? "vsync off (tearing allowed), own pacing"
                                                                       : "vsync off, own pacing (tearing not offered)") :
             G.own_pacing ? "vsync on, own pacing to the frame limit" : "vsync on, paced by the display");
    if (G.cfg_vsync == 1 && !G.own_pacing && G.sync_interval > 1) glog("each game frame shown for %d refreshes", G.sync_interval);
    if (G.cfg_vsync == 2 && hz > 0 && G.cfg_fps_limit > hz)
        glog("frame limit %d is above the display's %d Hz: frames beyond it are not shown in full", G.cfg_fps_limit, hz);
    glog("frame limit %d frames a second (FrameLimit; the game makes at most 64)", G.cfg_fps_limit);
}

/* whether presents may tear (needed for VSync=0 without waiting and for variable refresh), asked once */
static const GUID k_iid_factory5 = { 0x7632e1f5, 0xee65, 0x4dca, { 0x87, 0xfd, 0x84, 0xcd, 0x75, 0xf8, 0x83, 0x8d } };   /* IDXGIFactory5 */
static int check_tearing(void)
{
    IDXGIFactory1 *f1 = NULL;
    IDXGIFactory5 *f5 = NULL;
    BOOL ok = FALSE;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void **)&f1))) return 0;
    if (SUCCEEDED(IDXGIFactory1_QueryInterface(f1, &k_iid_factory5, (void **)&f5))) {
        if (FAILED(IDXGIFactory5_CheckFeatureSupport(f5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &ok, sizeof ok))) ok = FALSE;
        IDXGIFactory5_Release(f5);
    }
    IDXGIFactory1_Release(f1);
    return ok ? 1 : 0;
}

int d3d_open(HWND hwnd)
{
    DXGI_SWAP_CHAIN_DESC sd;
    D3D_FEATURE_LEVEL fl, want[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr;
    HMONITOR mon;
    MONITORINFO mi;
    IDXGIFactory *fac = NULL;
    IDXGIDevice *dxdev = NULL;
    IDXGIAdapter *ad = NULL;
    int i;

    {   /* real pixels, not DPI-scaled ones */
        HMODULE u = GetModuleHandleA("user32.dll");
        BOOL (WINAPI *aware)(void) = u ? (BOOL (WINAPI *)(void))GetProcAddress(u, "SetProcessDPIAware") : NULL;
        if (aware) aware();
    }
    {   /* how Windows scales this window (glide2x.dll makes the process DPI aware before the
         * game creates it; logged so a scaled desktop shows up in test logs) */
        HMODULE u = GetModuleHandleA("user32.dll");
        typedef HANDLE (WINAPI *gwdac_fn)(HWND);
        typedef int (WINAPI *gac_fn)(HANDLE);
        typedef UINT (WINAPI *gdw_fn)(HWND);
        gwdac_fn gwdac = u ? (gwdac_fn)GetProcAddress(u, "GetWindowDpiAwarenessContext") : NULL;
        gac_fn gac = u ? (gac_fn)GetProcAddress(u, "GetAwarenessFromDpiAwarenessContext") : NULL;
        gdw_fn gdw = u ? (gdw_fn)GetProcAddress(u, "GetDpiForWindow") : NULL;
        if (gwdac && gac) {
            int a = gac(gwdac(hwnd));
            glog("window DPI awareness: %s, DPI %u (%u%% scaling)", a == 2 ? "per monitor" : a == 1 ? "system" : a == 0 ? "UNAWARE (Windows stretches the image)" : "unknown",
                 gdw ? gdw(hwnd) : 0, gdw ? gdw(hwnd) * 100 / 96 : 0);
        }
    }
    G.hwnd = hwnd;
    mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    mi.cbSize = sizeof mi;
    GetMonitorInfoA(mon, &mi);
    if (G.cfg_windowed) {
        RECT r;
        G.out_w = G.cfg_width > 0 ? G.cfg_width : 1280;
        G.out_h = G.cfg_height > 0 ? G.cfg_height : 960;
        r.left = 0; r.top = 0; r.right = G.out_w; r.bottom = G.out_h;
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        SetWindowLongA(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPos(hwnd, HWND_TOP, mi.rcWork.left + 40, mi.rcWork.top + 40, r.right - r.left, r.bottom - r.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        /* borderless window covering the monitor (step 3: desktop resolution) */
        G.out_w = mi.rcMonitor.right - mi.rcMonitor.left;
        G.out_h = mi.rcMonitor.bottom - mi.rcMonitor.top;
        SetWindowLongA(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowLongA(hwnd, GWL_EXSTYLE, 0);
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, G.out_w, G.out_h,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    compute_layout();
    G.tearing_ok = check_tearing();
    choose_sync(mon);

    memset(&sd, 0, sizeof sd);
    sd.BufferCount = 2;
    sd.BufferDesc.Width = G.out_w;
    sd.BufferDesc.Height = G.out_h;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    if (G.tearing_ok) sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, want, 3, D3D11_SDK_VERSION,
                                       &sd, &sc, &dev, &fl, &ctx);
    if (FAILED(hr)) {
        glog("flip-model swap chain failed (0x%08lx), trying the legacy one", (unsigned long)hr);
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        sd.BufferCount = 1;
        sd.Flags = 0;
        G.tearing_ok = 0;                            /* the legacy model cannot tear in a window */
        if (G.cfg_vsync == 2) choose_sync(mon);
        hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, want, 3, D3D11_SDK_VERSION,
                                           &sd, &sc, &dev, &fl, &ctx);
    }
    if (FAILED(hr)) {
        glog("ERROR: could not create a Direct3D 11 device (0x%08lx)", (unsigned long)hr);
        return 0;
    }
    if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&dxdev)) &&
        SUCCEEDED(IDXGIDevice_GetAdapter(dxdev, &ad))) {
        DXGI_ADAPTER_DESC ade;
        if (SUCCEEDED(IDXGIAdapter_GetDesc(ad, &ade))) {
            char name[128];
            WideCharToMultiByte(CP_UTF8, 0, ade.Description, -1, name, sizeof name, NULL, NULL);
            glog("Direct3D 11 device: %s, feature level 0x%x", name, fl);
        }
        if (SUCCEEDED(IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&fac))) {
            IDXGIFactory_MakeWindowAssociation(fac, hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
            REL(fac);
        }
    }
    REL(ad);
    REL(dxdev);
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb_tex);
    ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb_tex, NULL, &bb_rtv);
    if (G.safe_mode) glog("safe mode (Shift held at start): default display settings this run; nfs2glide.ini unchanged");
    glog("output %dx%d (%s), 3D rendered at %dx%d, image at %d,%d", G.out_w, G.out_h,
         G.cfg_windowed ? "window" : "borderless full screen", G.rt_w, G.rt_h, G.view_x, G.view_y);
    glog("picture: 32-bit colour (R8G8B8A8 render targets and swap chain, no 16-bit dither); anisotropic %s; %s%s",
         G.cfg_aniso ? "on" : "off", G.cfg_crt ? "CRT filter" : "no CRT filter", G.cfg_int_scale ? ", whole multiples" : "");
    if (G.cfg_aniso) glog("anisotropic: up to %d samples, the race view and the mirror box's 3D view only", G.cfg_aniso);
    if (G.wide) glog("widescreen: races Hor+ across %dx%d; menus and 2D in the 4:3 box %d wide at %d", G.rt_w, G.rt_h, G.box_w, G.box_x);
    else glog("widescreen: %s", G.cfg_wide ? "on, but the output is not wider than 4:3" : "off (Widescreen=0)");

    if (!create_shaders()) { d3d_close(); return 0; }
    create_resources();
    front_idx = 0;
    for (i = 0; i < 2; i++) {
        static const float black[4] = { 0, 0, 0, 1 };
        ID3D11DeviceContext_ClearRenderTargetView(ctx, rt_rtv[i], black);
    }
    ID3D11DeviceContext_ClearDepthStencilView(ctx, ds_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    npend = 0;
    batch_target = -1;
    G.dirty = 1;
    G.last_swap_ms = G.last_present_ms = gnow_ms();
    front_flush_start();
    return 1;
}

/* Widescreen: when the window changes shape (Alt+Enter, resizing), the render target takes the new
 * shape. The game redraws its next frame into it; a picture held only on the GPU is lost, so each
 * buffer gets its CPU copy back when that copy is current (menus drawn through the LFB). */
static void resize_targets(void)
{
    int ow = G.rt_w, oh = G.rt_h, i;
    static const float black[4] = { 0, 0, 0, 1 };
    compute_layout();
    if (G.rt_w == ow && G.rt_h == oh) return;
    d3d_flush();
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 0, NULL, NULL);
    for (i = 0; i < 2; i++) { REL(rt_rtv[i]); REL(rt_srv[i]); REL(rt_tex[i]); }
    REL(ds_dsv); REL(ds_tex);
    for (i = 0; i < 2; i++)
        make_tex2d(G.rt_w, G.rt_h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
                   D3D11_USAGE_DEFAULT, 0, &rt_tex[i], &rt_srv[i], &rt_rtv[i]);
    {
        D3D11_TEXTURE2D_DESC td;
        memset(&td, 0, sizeof td);
        td.Width = G.rt_w; td.Height = G.rt_h; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_D32_FLOAT; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Device_CreateTexture2D(dev, &td, NULL, &ds_tex);
        ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)ds_tex, NULL, &ds_dsv);
    }
    for (i = 0; i < 2; i++) ID3D11DeviceContext_ClearRenderTargetView(ctx, rt_rtv[i], black);
    ID3D11DeviceContext_ClearDepthStencilView(ctx, ds_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    for (i = 0; i < 2; i++)
        if (!G.gpu_newer[i]) d3d_lfb_upload(i, 0, 0, FB_W, FB_H);
    G.dirty = 1;
    glog("widescreen: render target now %dx%d (%s)", G.rt_w, G.rt_h, G.wide ? "wide, 2D in the 4:3 box" : "4:3");
}

void d3d_release_textures(void)
{
    int i;
    for (i = 0; i < tex_count; i++) {
        REL(tex_list[i]->srv);
        REL(tex_list[i]->tex);
        HeapFree(GetProcessHeap(), 0, tex_list[i]);
    }
    tex_count = 0;
    G.bound[0] = G.bound[1] = NULL;
}

#if NFS2_DEBUG
static void osd_release(void);
#endif

void d3d_close(void)
{
    int i;
    if (!dev) return;
    front_flush_stop();
    if (ctx) ID3D11DeviceContext_ClearState(ctx);
    d3d_release_textures();
    for (i = 0; i < nblend; i++) REL(blend_cache[i].s);
    for (i = 0; i < ndepth; i++) REL(depth_cache[i].s);
    for (i = 0; i < nsamp; i++) REL(samp_cache[i].s);
    nblend = ndepth = nsamp = 0;
    for (i = 0; i < 2; i++) { REL(rt_rtv[i]); REL(rt_srv[i]); REL(rt_tex[i]); }
    REL(ds_dsv); REL(ds_tex);
    REL(lfb_srv); REL(lfb_tex); REL(rb_rtv); REL(rb_tex); REL(rb_staging);
    REL(pal_srv); REL(pal_tex);
    REL(vb); REL(cb_main); REL(cb_util);
    REL(rs); REL(smp_point); REL(smp_linear); REL(ds_clear); REL(ds_off); REL(bs_off);
    REL(vs_main); REL(vs_full); REL(ps_main); REL(ps_clear); REL(ps_lfb); REL(ps_readback); REL(ps_present);
    REL(ps_crt); REL(vs_crt); REL(cb_crt);
    REL(ps_mirror); d3d_mirror_release();
#if NFS2_DEBUG
    osd_release();
#endif
    REL(layout);
    REL(bb_rtv); REL(bb_tex);
    REL(sc);
    REL(ctx);
    REL(dev);
    npend = 0;
    glog("Direct3D closed");
}

/* ------------------------------------------------------------------------- */
/* state objects                                                             */
/* ------------------------------------------------------------------------- */
static D3D11_BLEND map_blend(int f, int dst, int alpha)
{
    switch (f) {
    case 0: return D3D11_BLEND_ZERO;
    case 1: return D3D11_BLEND_SRC_ALPHA;
    case 2: return dst ? (alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR)
                       : (alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR);
    case 3: return D3D11_BLEND_DEST_ALPHA;
    case 4: return D3D11_BLEND_ONE;
    case 5: return D3D11_BLEND_INV_SRC_ALPHA;
    case 6: return dst ? (alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR)
                       : (alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR);
    case 7: return D3D11_BLEND_INV_DEST_ALPHA;
    case 15: return dst ? (alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR) : D3D11_BLEND_SRC_ALPHA_SAT;
    default: return dst ? D3D11_BLEND_ZERO : D3D11_BLEND_ONE;
    }
}

static ID3D11BlendState *get_blend(void)
{
    uint32_t key = (G.blend_rgb_sf & 15) | ((G.blend_rgb_df & 15) << 4) | ((G.blend_a_sf & 15) << 8) |
                   ((G.blend_a_df & 15) << 12) | (G.color_mask_rgb << 16) | (G.color_mask_a << 17);
    D3D11_BLEND_DESC d;
    int i;
    for (i = 0; i < nblend; i++) if (blend_cache[i].key == key) return blend_cache[i].s;
    memset(&d, 0, sizeof d);
    d.RenderTarget[0].BlendEnable = !(G.blend_rgb_sf == 4 && G.blend_rgb_df == 0 && G.blend_a_sf == 4 && G.blend_a_df == 0);
    d.RenderTarget[0].SrcBlend = map_blend(G.blend_rgb_sf, 0, 0);
    d.RenderTarget[0].DestBlend = map_blend(G.blend_rgb_df, 1, 0);
    d.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    d.RenderTarget[0].SrcBlendAlpha = map_blend(G.blend_a_sf, 0, 1);
    d.RenderTarget[0].DestBlendAlpha = map_blend(G.blend_a_df, 1, 1);
    d.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    d.RenderTarget[0].RenderTargetWriteMask = (G.color_mask_rgb ? 7 : 0) | (G.color_mask_a ? 8 : 0);
    if (nblend == MAX_STATES) { REL(blend_cache[0].s); blend_cache[0] = blend_cache[--nblend]; }
    blend_cache[nblend].key = key;
    ID3D11Device_CreateBlendState(dev, &d, &blend_cache[nblend].s);
    return blend_cache[nblend++].s;
}

static ID3D11DepthStencilState *get_depth(void)
{
    int on = G.depth_mode != GR_DEPTHBUFFER_DISABLE;
    uint32_t key = (on ? 1 : 0) | ((G.depth_func & 7) << 1) | (G.depth_mask << 4);
    D3D11_DEPTH_STENCIL_DESC d;
    int i;
    for (i = 0; i < ndepth; i++) if (depth_cache[i].key == key) return depth_cache[i].s;
    memset(&d, 0, sizeof d);
    d.DepthEnable = on;
    d.DepthWriteMask = (on && G.depth_mask) ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = (D3D11_COMPARISON_FUNC)((G.depth_func & 7) + 1);   /* GR_CMP_x + 1 = D3D11_COMPARISON_x */
    if (ndepth == MAX_STATES) { REL(depth_cache[0].s); depth_cache[0] = depth_cache[--ndepth]; }
    depth_cache[ndepth].key = key;
    ID3D11Device_CreateDepthStencilState(dev, &d, &depth_cache[ndepth].s);
    return depth_cache[ndepth++].s;
}

static ID3D11SamplerState *get_sampler(int t)
{
    int lin = G.tex_filter_min[t] || G.tex_filter_mag[t];
    int mip = G.tex_mipmode[t] != GR_MIPMAP_DISABLE;
    int bias = (int)(G.tex_lodbias[t] * 16.0f) & 0xFFF;
    uint32_t key = (lin ? 1 : 0) | (mip << 1) | (G.tex_clamp_s[t] << 2) | (G.tex_clamp_t[t] << 3) | (bias << 4);
    D3D11_SAMPLER_DESC d;
    int i;
    for (i = 0; i < nsamp; i++) if (samp_cache[i].key == key) return samp_cache[i].s;
    memset(&d, 0, sizeof d);
    /* Voodoo has no linear filtering between mip levels without trilinear mode */
    d.Filter = lin ? D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_POINT;
    d.AddressU = G.tex_clamp_s[t] ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
    d.AddressV = G.tex_clamp_t[t] ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
    d.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    d.MipLODBias = G.tex_lodbias[t];
    d.MaxLOD = mip ? D3D11_FLOAT32_MAX : 0.0f;
    d.ComparisonFunc = D3D11_COMPARISON_NEVER;
    if (nsamp == MAX_STATES) { REL(samp_cache[0].s); samp_cache[0] = samp_cache[--nsamp]; }
    samp_cache[nsamp].key = key;
    ID3D11Device_CreateSamplerState(dev, &d, &samp_cache[nsamp].s);
    return samp_cache[nsamp++].s;
}

/* ------------------------------------------------------------------------- */
/* drawing                                                                   */
/* ------------------------------------------------------------------------- */
static void set_target(int buf)
{
    int idx = buf == 0 ? front_idx : 1 - front_idx;
    D3D11_VIEWPORT vp;
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rt_rtv[idx], ds_dsv);
    vp.TopLeftX = 0; vp.TopLeftY = 0; vp.Width = (float)G.rt_w; vp.Height = (float)G.rt_h;
    vp.MinDepth = 0; vp.MaxDepth = 1;
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
}

/* The 3dfx mirror box's picture (layer 2) this frame, in render pixels, so the cockpit dash (drawn after it
 * and before the HUD) can be kept from covering it: glide2x.dll saves it before the dash and puts it back
 * after (nfs2glide_box_keep). The box's frame is HUD and drawn later anyway. */
static D3D11_RECT box_acc;
static int box_have, box_saved;
static D3D11_BOX box_b;
static ID3D11Texture2D *box_tex;
static int box_tw, box_th;
static void clip_rect(D3D11_RECT *r);
static void box_note(void)
{
    D3D11_RECT r;
    clip_rect(&r);
    if (r.right <= r.left || r.bottom <= r.top) return;
    if (!box_have) { box_acc = r; box_have = 1; return; }
    if (r.left < box_acc.left) box_acc.left = r.left;
    if (r.top < box_acc.top) box_acc.top = r.top;
    if (r.right > box_acc.right) box_acc.right = r.right;
    if (r.bottom > box_acc.bottom) box_acc.bottom = r.bottom;
}

static void set_scissor(void)
{
    D3D11_RECT r;
    clip_rect(&r);
    ID3D11DeviceContext_RSSetScissorRects(ctx, 1, &r);
}

static void fill_tex_constants(int t, uint32_t *texinfo, float *su, float *sv)
{
    TexEntry *e = G.bound[t];
    if (!e) { texinfo[0] = 0; *su = *sv = 1.0f / 256.0f; return; }
    texinfo[0] = e->kind; texinfo[1] = e->width; texinfo[2] = e->height;
    texinfo[3] = G.tex_mipmode[t] != GR_MIPMAP_DISABLE ? e->levels : 1;
    {   /* Glide s/t run 0..256 along the longer side of the largest level */
        int big = e->width > e->height ? e->width : e->height;
        *su = 1.0f / (256.0f * e->width / big);
        *sv = 1.0f / (256.0f * e->height / big);
    }
}

static void apply_state(void)
{
    D3D11_MAPPED_SUBRESOURCE m;
    ID3D11ShaderResourceView *srvs[5] = { NULL, NULL, NULL, NULL, pal_srv };
    ID3D11SamplerState *smps[2];
    UINT stride = sizeof(GVtx), off = 0;
    static const float bf[4] = { 0, 0, 0, 0 };

    fill_tex_constants(0, G.cb.tex0, &G.cb.stScale[0], &G.cb.stScale[1]);
    fill_tex_constants(1, G.cb.tex1, &G.cb.stScale[2], &G.cb.stScale[3]);
    G.cb.tsamp[0] = G.tex_filter_min[0] || G.tex_filter_mag[0];
    G.cb.tsamp[1] = G.tex_mipmode[0] != GR_MIPMAP_DISABLE;
    G.cb.tsamp[2] = G.tex_filter_min[1] || G.tex_filter_mag[1];
    G.cb.tsamp[3] = G.tex_mipmode[1] != GR_MIPMAP_DISABLE;
    G.cb.tclamp[0] = G.tex_clamp_s[0]; G.cb.tclamp[1] = G.tex_clamp_t[0];
    G.cb.tclamp[2] = G.tex_clamp_s[1]; G.cb.tclamp[3] = G.tex_clamp_t[1];
    G.cb.lodBias[0] = G.tex_lodbias[0]; G.cb.lodBias[1] = G.tex_lodbias[1];
    /* Anisotropic: most samples a pixel takes, in the main 3D view only (layer 1); 1 elsewhere (no change) */
    G.cb.lodBias[2] = ((G.layer == 1 || G.layer == 2) && G.cfg_aniso >= 2) ? (float)G.cfg_aniso : 1.0f;
    G.cb.inv[2] = G.depth_mode;
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)cb_main, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        memcpy(m.pData, &G.cb, sizeof G.cb);
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)cb_main, 0);
    }
    if (G.bound[0]) srvs[G.bound[0]->kind == 1 ? 0 : 1] = G.bound[0]->srv;
    if (G.bound[1]) srvs[G.bound[1]->kind == 1 ? 2 : 3] = G.bound[1]->srv;
    smps[0] = get_sampler(0);
    smps[1] = get_sampler(1);

    ID3D11DeviceContext_IASetInputLayout(ctx, layout);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 1, &vb, &stride, &off);
    ID3D11DeviceContext_VSSetShader(ctx, vs_main, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &cb_main);
    ID3D11DeviceContext_PSSetShader(ctx, ps_main, NULL, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cb_main);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 5, srvs);
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 2, smps);
    ID3D11DeviceContext_RSSetState(ctx, rs);
    ID3D11DeviceContext_OMSetBlendState(ctx, get_blend(), bf, 0xFFFFFFFF);
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, get_depth(), 0);
    set_target(G.render_buffer);
    set_scissor();
    batch_target = G.render_buffer;
    if (G.layer == 2) box_note();
}

void d3d_flush(void)
{
    D3D11_MAPPED_SUBRESOURCE m;
    D3D11_MAP mode = D3D11_MAP_WRITE_NO_OVERWRITE;
    if (!npend || !ctx) { npend = 0; return; }
    if (vb_pos + npend > VB_VERTS) { vb_pos = 0; mode = D3D11_MAP_WRITE_DISCARD; }
    if (vb_pos == 0) mode = D3D11_MAP_WRITE_DISCARD;
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)vb, 0, mode, 0, &m))) {
        memcpy((GVtx *)m.pData + vb_pos, pend, sizeof(GVtx) * npend);
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)vb, 0);
        ID3D11DeviceContext_Draw(ctx, npend, vb_pos);
        vb_pos += npend;
        G.draws++;
        G.tris += npend / 3;
    }
    if (batch_target >= 0) {
        G.gpu_newer[batch_target] = 1;
        if (batch_target == 0) G.front_dirty = 1;
    }
    npend = 0;
}

void d3d_state_changed(void) { d3d_flush(); G.dirty = 1; }

void d3d_add_tris(const GVtx *v, int n)
{
    if (!ctx) return;
    if (G.dirty) {
        d3d_flush();
        apply_state();
        G.dirty = 0;
    }
    if (npend + n > VB_VERTS) d3d_flush();
    memcpy(pend + npend, v, sizeof(GVtx) * n);
    npend += n;
}

/* full-screen pass with the util shaders; restores Glide state afterwards */
static void util_pass(ID3D11PixelShader *ps, ID3D11RenderTargetView *rtv, ID3D11DepthStencilView *dsv,
                      int vx, int vy, int vw, int vh, ID3D11DepthStencilState *dss,
                      ID3D11ShaderResourceView *srv_l, ID3D11ShaderResourceView *srv_s, ID3D11SamplerState *smp,
                      const float *color, const float *p0, const uint32_t *u0, const D3D11_RECT *scissor)
{
    D3D11_VIEWPORT vp;
    D3D11_MAPPED_SUBRESOURCE m;
    ID3D11ShaderResourceView *srvs[2];
    D3D11_RECT full;
    static const float bf[4] = { 0, 0, 0, 0 };
    struct { float color[4]; float p0[4]; uint32_t u0[4]; } u;
    memset(&u, 0, sizeof u);
    if (color) memcpy(u.color, color, 16);
    if (p0) memcpy(u.p0, p0, 16);
    if (u0) memcpy(u.u0, u0, 16);
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)cb_util, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        memcpy(m.pData, &u, sizeof u);
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)cb_util, 0);
    }
    srvs[0] = srv_l; srvs[1] = srv_s;
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, dsv);
    vp.TopLeftX = (float)vx; vp.TopLeftY = (float)vy; vp.Width = (float)vw; vp.Height = (float)vh;
    vp.MinDepth = 0; vp.MaxDepth = 1;
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    full.left = vx; full.top = vy; full.right = vx + vw; full.bottom = vy + vh;
    ID3D11DeviceContext_RSSetScissorRects(ctx, 1, scissor ? scissor : &full);
    ID3D11DeviceContext_RSSetState(ctx, rs);
    ID3D11DeviceContext_IASetInputLayout(ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, vs_full, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cb_util);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, srvs);
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &smp);
    ID3D11DeviceContext_OMSetBlendState(ctx, util_bs ? util_bs : bs_off, bf, 0xFFFFFFFF);
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, dss, 0);
    ID3D11DeviceContext_Draw(ctx, 3, 0);
    srvs[0] = srvs[1] = NULL;
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, srvs);
    G.dirty = 1;   /* the next Glide draw re-applies its state */
}


void d3d_clear(FxU32 color, FxU32 alpha, FxU32 depth)
{
    float c[4], p[4] = { 0, 0, 0, 0 };
    D3D11_RECT r;
    int idx;
    if (!ctx) return;
    d3d_flush();
    idx = G.render_buffer == 0 ? front_idx : 1 - front_idx;
    c[0] = ((color >> 16) & 255) / 255.0f;
    c[1] = ((color >> 8) & 255) / 255.0f;
    c[2] = (color & 255) / 255.0f;
    c[3] = (alpha & 255) / 255.0f;
    p[0] = (depth & 0xFFFF) / 65535.0f;
    clip_rect(&r);
    /* a clear of the whole 640x480 screen clears the whole picture, side strips included */
    if (G.clip[0] <= 0 && G.clip[1] <= 0 && G.clip[2] >= FB_W && G.clip[3] >= FB_H) {
        r.left = 0; r.top = 0; r.right = G.rt_w; r.bottom = G.rt_h;
    }
    if (r.left <= 0 && r.top <= 0 && r.right >= G.rt_w && r.bottom >= G.rt_h) {
        if (G.color_mask_rgb) ID3D11DeviceContext_ClearRenderTargetView(ctx, rt_rtv[idx], c);
        if (G.depth_mask) ID3D11DeviceContext_ClearDepthStencilView(ctx, ds_dsv, D3D11_CLEAR_DEPTH, p[0], 0);
    } else {
        util_pass(ps_clear, rt_rtv[idx], G.depth_mask ? ds_dsv : NULL, 0, 0, G.rt_w, G.rt_h,
                  G.depth_mask ? ds_clear : ds_off, NULL, NULL, smp_point, c, p, NULL, &r);
    }
    G.gpu_newer[G.render_buffer == 0 ? 0 : 1] = 1;
    if (G.render_buffer == 0) G.front_dirty = 1;
}

/* ------------------------------------------------------------------------- */
/* LFB                                                                       */
/* ------------------------------------------------------------------------- */
void d3d_lfb_upload(int buf, int x, int y, int w, int h)
{
    D3D11_MAPPED_SUBRESOURCE m;
    uint32_t u[4] = { 0, 0, 0, 0 };
    int idx = buf == 0 ? front_idx : 1 - front_idx, row;
    D3D11_RECT r;
    if (!ctx) return;
    d3d_flush();
    if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)lfb_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    for (row = 0; row < FB_H; row++)
        memcpy((uint8_t *)m.pData + row * m.RowPitch, G.shadow[buf] + row * FB_W, FB_W * 2);
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)lfb_tex, 0);
    u[0] = G.cfg_menu_linear ? 1 : 0;
    /* draw only the rectangle that was written (pixel edges scaled to the render size) */
    /* the 640x480 LFB picture always goes in the centred 4:3 box (the whole target when 4:3) */
    if (lfb_ck()) {                     /* cockpit (its mirror): whole width, dropped down */
        float y0 = G.ck_oy * G.sy, hh = FB_H * G.ck_s * G.sy;
        r.left = (LONG)floorf(rx(x, 0) + 0.5f); r.top = (LONG)floorf(y0 + y * G.ck_s * G.sy + 0.5f);
        r.right = (LONG)floorf(rx(x + w, 0) + 0.5f); r.bottom = (LONG)floorf(y0 + (y + h) * G.ck_s * G.sy + 0.5f);
        if (r.top < 0) r.top = 0;
        if (r.bottom > G.rt_h) r.bottom = G.rt_h;
        if (r.bottom > r.top)
            util_pass(ps_lfb, rt_rtv[idx], NULL, 0, y0, G.rt_w, hh, ds_off, lfb_srv, NULL, smp_point, NULL, NULL, u, &r);
        G.gpu_newer[buf] = 0;
        return;
    }
    r.left = (LONG)floorf(rx(x, 1) + 0.5f); r.top = (LONG)floorf(y * G.sy + 0.5f);
    r.right = (LONG)floorf(rx(x + w, 1) + 0.5f); r.bottom = (LONG)floorf((y + h) * G.sy + 0.5f);
    util_pass(ps_lfb, rt_rtv[idx], NULL, G.box_x, 0, G.box_w, G.rt_h, ds_off, lfb_srv, NULL, smp_point, NULL, NULL, u, &r);
    G.gpu_newer[buf] = 0;
}

void d3d_lfb_sync_to_shadow(int buf)
{
    D3D11_MAPPED_SUBRESOURCE m;
    int idx = buf == 0 ? front_idx : 1 - front_idx, row;
    static int count;
    if (!ctx) return;
    FSI(g_fs.readback++);
#if NFS2_DEBUG
    double t0 = gnow_ms();
#endif
    d3d_flush();
    if (count++ < 10) glog("LFB read of GPU-rendered %s buffer: reading back from the GPU", buf ? "back" : "front");
    {   /* read the centred 4:3 box (p0.z, p0.w: u scale and offset; the whole target when 4:3) */
        /* cockpit: the whole width, v = (ck_oy + y * ck_s) / 480 (p0.x, p0.y: v scale and offset) */
        float p[4] = { 1, 0, G.box_k, (float)G.box_x / G.rt_w };
        G.shadow_ck[buf] = lfb_ck();
        if (G.shadow_ck[buf]) { p[0] = G.ck_s; p[1] = G.ck_oy / FB_H; p[2] = 1; p[3] = 0; }
        util_pass(ps_readback, rb_rtv, NULL, 0, 0, FB_W, FB_H, ds_off, NULL, rt_srv[idx], smp_point, NULL, p, NULL, NULL);
    }
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)rb_staging, (ID3D11Resource *)rb_tex);
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)rb_staging, 0, D3D11_MAP_READ, 0, &m))) {
        for (row = 0; row < FB_H; row++)
            memcpy(G.shadow[buf] + row * FB_W, (uint8_t *)m.pData + row * m.RowPitch, FB_W * 2);
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)rb_staging, 0);
    }
    G.gpu_newer[buf] = 0;
    FSI(g_fs.readback_ms += gnow_ms() - t0);
}

/* ------------------------------------------------------------------------- */
/* native-resolution cockpit mirror                                          */
/* ------------------------------------------------------------------------- */
/* The cockpit mirror used to be kept to its glass by 640x480 LFB copies: the forward view under the
 * mirror saved before the game draws its mirror view, and put back around the glass afterwards. Scaled
 * up (and with the cockpit dropped down at a scale that is not a whole number), those copies did not
 * line up with the art's edges, which showed as a line beside the F50's mirror and see-through edges on
 * the F355's mirror frame. Here the same steps are done on the GPU at the render size: the forward view
 * is copied before the mirror view is drawn, and afterwards one pass puts it back wherever the mask
 * (built by glide2x.dll from the dash art, in 640x480 art pixels) is not mirror glass:
 *   0 the forward view, 2 the mirror (left as drawn), 3 glass left of the view (DSH01): the view's
 *   left column, 4 the McLaren F1's left mirror: the view moved right by its x. */
static ID3D11Texture2D *mir_tex[2];             /* 0: forward view saved, 1: copy of the mirror view */
static ID3D11ShaderResourceView *mir_srv[2];
static ID3D11Texture2D *mmask_tex;
static ID3D11ShaderResourceView *mmask_srv;
static int mir_tw, mir_th;                      /* size of mir_tex (the render target's when made) */
static int mm_x, mm_y, mm_w, mm_h, mm_src;      /* the mask's rectangle (art pixels), the view's left x */
static int mir_saved;                           /* the forward view was saved this frame */
static D3D11_BOX mir_box;                       /* the render pixels saved */
static float mir_map[4];                        /* render x = [0] + art x * [1], y = [2] + art y * [3] */

void d3d_mirror_release(void)
{
    int i;
    for (i = 0; i < 2; i++) { REL(mir_srv[i]); REL(mir_tex[i]); }
    REL(mmask_srv); REL(mmask_tex);
    mir_tw = mir_th = 0; mm_w = mm_h = 0; mir_saved = 0;
    REL(box_tex); box_tw = box_th = 0; box_have = box_saved = 0;
}

int d3d_mirror_mask(int x, int y, int w, int h, const unsigned char *m, int src_x)
{
    D3D11_TEXTURE2D_DESC d;
    D3D11_SUBRESOURCE_DATA init;
    if (!dev || !ps_mirror || w <= 0 || h <= 0 || w > FB_W || h > FB_H) return 0;
    REL(mmask_srv); REL(mmask_tex);
    memset(&d, 0, sizeof d);
    d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R8_UINT;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    init.pSysMem = m; init.SysMemPitch = w; init.SysMemSlicePitch = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(dev, &d, &init, &mmask_tex))) { mmask_tex = NULL; return 0; }
    if (FAILED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)mmask_tex, NULL, &mmask_srv))) {
        REL(mmask_tex); return 0;
    }
    mm_x = x; mm_y = y; mm_w = w; mm_h = h; mm_src = src_x;
    mir_saved = 0;
    glog("mirror: native-resolution mirror on, mask %dx%d at (%d,%d), view left x %d", w, h, x, y, src_x);
    return 1;
}

/* the art-to-render mapping now: the cockpit's (whole width, dropped down) or the 4:3 box */
static void mirror_mapping(void)
{
    if (lfb_ck()) {
        mir_map[0] = 0; mir_map[1] = G.sx;
        mir_map[2] = G.ck_oy * G.sy; mir_map[3] = G.ck_s * G.sy;
    } else {
        mir_map[0] = G.wide ? (float)G.box_x : 0; mir_map[1] = G.wide ? (float)G.box_w / FB_W : G.sx;
        mir_map[2] = 0; mir_map[3] = G.sy;
    }
}

/* the mask's rectangle in render pixels, 2 pixels wider all round (rounding of the game's own clip) */
static int mirror_rect(D3D11_BOX *b)
{
    int l = (int)floorf(mir_map[0] + mm_x * mir_map[1]) - 2, r = (int)ceilf(mir_map[0] + (mm_x + mm_w) * mir_map[1]) + 2;
    int t = (int)floorf(mir_map[2] + mm_y * mir_map[3]) - 2, bt = (int)ceilf(mir_map[2] + (mm_y + mm_h) * mir_map[3]) + 2;
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > G.rt_w) r = G.rt_w;
    if (bt > G.rt_h) bt = G.rt_h;
    if (r <= l || bt <= t) return 0;
    b->left = l; b->right = r; b->top = t; b->bottom = bt; b->front = 0; b->back = 1;
    return 1;
}

static int mirror_textures(void)
{
    int i;
    if (mir_tex[0] && mir_tw == G.rt_w && mir_th == G.rt_h) return 1;
    for (i = 0; i < 2; i++) { REL(mir_srv[i]); REL(mir_tex[i]); }
    for (i = 0; i < 2; i++)
        make_tex2d(G.rt_w, G.rt_h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0,
                   &mir_tex[i], &mir_srv[i], NULL);
    if (!mir_srv[0] || !mir_srv[1]) { for (i = 0; i < 2; i++) { REL(mir_srv[i]); REL(mir_tex[i]); } mir_tw = mir_th = 0; return 0; }
    mir_tw = G.rt_w; mir_th = G.rt_h;
    return 1;
}

static int draw_idx(void) { return G.render_buffer == 0 ? front_idx : 1 - front_idx; }

/* before the game draws its mirror view: save the forward view under the mirror */
int d3d_mirror_save(void)
{
    mir_saved = 0;
    if (!ctx || !mmask_srv || !mirror_textures()) return 0;
    d3d_flush();
    mirror_mapping();
    if (!mirror_rect(&mir_box)) return 0;
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)mir_tex[0], 0, mir_box.left, mir_box.top, 0,
                                              (ID3D11Resource *)rt_tex[draw_idx()], 0, &mir_box);
    mir_saved = 1;
    return 1;
}

/* at HUD time: the forward view back wherever the mask is not glass (the mirror frame is drawn next) */
int d3d_mirror_restore(void)
{
    float c[4] = { 0, 0, 0, 0 };
    uint32_t u[4];
    D3D11_RECT r;
    ID3D11ShaderResourceView *m = NULL;
    int idx = draw_idx(), buf = G.render_buffer == 0 ? 0 : 1;
    if (!ctx || !mir_saved || !mmask_srv || mir_tw != G.rt_w || mir_th != G.rt_h) { mir_saved = 0; return 0; }
    mir_saved = 0;
    d3d_flush();
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)mir_tex[1], 0, mir_box.left, mir_box.top, 0,
                                              (ID3D11Resource *)rt_tex[idx], 0, &mir_box);
    c[0] = floorf(mir_map[0] + (mm_src + 0.5f) * mir_map[1]);                /* the view's left column */
    c[1] = floorf(mm_src * mir_map[1] + 0.5f);                               /* the left mirror's offset */
    u[0] = (uint32_t)mm_x; u[1] = (uint32_t)mm_y; u[2] = (uint32_t)mm_w; u[3] = (uint32_t)mm_h;
    r.left = mir_box.left; r.top = mir_box.top; r.right = mir_box.right; r.bottom = mir_box.bottom;
    ID3D11DeviceContext_PSSetShaderResources(ctx, 2, 1, &mir_srv[1]);
    util_pass(ps_mirror, rt_rtv[idx], NULL, 0, 0, G.rt_w, G.rt_h, ds_off, mmask_srv, mir_srv[0], smp_point,
              c, mir_map, u, &r);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 2, 1, &m);
    G.gpu_newer[buf] = 1;
    if (buf == 0) G.front_dirty = 1;
    return 1;
}

/* op 0: save the mirror box's picture drawn so far this frame (1 if there is one); op 1: put it back */
int d3d_box_keep(int op)
{
    int idx = draw_idx(), buf = G.render_buffer == 0 ? 0 : 1;
    if (!ctx) return 0;
    if (op == 0) {
        box_saved = 0;
        if (!box_have) return 0;
        if (!box_tex || box_tw != G.rt_w || box_th != G.rt_h) {
            REL(box_tex); box_tw = box_th = 0;
            make_tex2d(G.rt_w, G.rt_h, DXGI_FORMAT_R8G8B8A8_UNORM, 0, D3D11_USAGE_DEFAULT, 0, &box_tex, NULL, NULL);
            if (!box_tex) return 0;
            box_tw = G.rt_w; box_th = G.rt_h;
        }
        d3d_flush();
        box_b.left = box_acc.left < 0 ? 0 : box_acc.left; box_b.top = box_acc.top < 0 ? 0 : box_acc.top;
        box_b.right = box_acc.right > G.rt_w ? G.rt_w : box_acc.right;
        box_b.bottom = box_acc.bottom > G.rt_h ? G.rt_h : box_acc.bottom;
        box_b.front = 0; box_b.back = 1;
        if (box_b.right <= box_b.left || box_b.bottom <= box_b.top) return 0;
        ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)box_tex, 0, box_b.left, box_b.top, 0,
                                                  (ID3D11Resource *)rt_tex[idx], 0, &box_b);
        box_saved = 1;
        return 1;
    }
    if (!box_saved || box_tw != G.rt_w || box_th != G.rt_h) { box_saved = 0; return 0; }
    box_saved = 0;
    d3d_flush();
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)rt_tex[idx], 0, box_b.left, box_b.top, 0,
                                              (ID3D11Resource *)box_tex, 0, &box_b);
    G.gpu_newer[buf] = 1;
    if (buf == 0) G.front_dirty = 1;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* presentation                                                              */
/* ------------------------------------------------------------------------- */
static void dump_backbuffer(void)
{
    D3D11_TEXTURE2D_DESC d;
    ID3D11Texture2D *st = NULL;
    D3D11_MAPPED_SUBRESOURCE m;
    char path[MAX_PATH], *s;
    HANDLE f;
    DWORD wr;
    int y, x;
    ID3D11Texture2D_GetDesc(bb_tex, &d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(dev, &d, NULL, &st))) return;
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)st, (ID3D11Resource *)bb_tex);
    GetModuleFileNameA(NULL, path, sizeof path);
    s = strrchr(path, '\\');
    if (s) s[1] = 0;
    {
        char name[64], dir[MAX_PATH];
        _snprintf(name, sizeof name, "glide_frame_%u.bmp", present_count);
        strcpy(dir, path);
        _snprintf(path, sizeof path, "%slogs\\%s", dir, name);
    }
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
        BITMAPFILEHEADER fh;
        BITMAPINFOHEADER ih;
        uint8_t *line = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, d.Width * 3 + 4);
        int pitch = (d.Width * 3 + 3) & ~3;
        memset(&fh, 0, sizeof fh); memset(&ih, 0, sizeof ih);
        fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + pitch * d.Height;
        ih.biSize = sizeof ih; ih.biWidth = d.Width; ih.biHeight = d.Height; ih.biPlanes = 1; ih.biBitCount = 24;
        f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE && line) {
            WriteFile(f, &fh, sizeof fh, &wr, NULL);
            WriteFile(f, &ih, sizeof ih, &wr, NULL);
            for (y = (int)d.Height - 1; y >= 0; y--) {
                const uint8_t *p = (const uint8_t *)m.pData + y * m.RowPitch;
                for (x = 0; x < (int)d.Width; x++) { line[x * 3] = p[x * 4 + 2]; line[x * 3 + 1] = p[x * 4 + 1]; line[x * 3 + 2] = p[x * 4]; }
                WriteFile(f, line, pitch, &wr, NULL);
            }
            CloseHandle(f);
            glog("saved %s", path);
        }
        if (line) HeapFree(GetProcessHeap(), 0, line);
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)st, 0);
    }
    REL(st);
}

/* CRT=1: Hyllian's CRT filter from the render target to the back buffer (crt_hyllian.h). Mask layout by
 * the output's height unless CrtLayout is set: the 2x2 shadow mask up to 1440 lines, the slot mask above. */
static void crt_pass(int idx, int vx, int vy, int vw, int vh, const float *p)
{
    D3D11_MAPPED_SUBRESOURCE m;
    float c[16];
    float layout = G.crt_p[7] >= 0 ? G.crt_p[7] : (G.out_h > 1440 ? 14.0f : 2.0f);
    static int logged;
    c[0] = (float)G.rt_w; c[1] = (float)G.rt_h; c[2] = (float)vx; c[3] = (float)vy;
    c[4] = G.crt_p[0]; c[5] = p[1]; c[6] = p[2]; c[7] = p[3];
    c[8] = G.crt_p[1]; c[9] = G.crt_p[2]; c[10] = G.crt_p[3]; c[11] = G.crt_p[4];
    c[12] = layout; c[13] = G.crt_p[8]; c[14] = G.crt_p[5]; c[15] = G.crt_p[6];
    if (!logged++)
        glog("CRT filter: %dx%d source to %dx%d at %d,%d (%s), mask layout %d at %.2f, scanlines %.2f, beam %.2f to %.2f, boost %.2f, gamma %.1f/%.1f",
             G.rt_w, G.rt_h, vw, vh, vx, vy, G.cfg_int_scale ? "whole multiple" : "fitted", (int)layout, c[4], c[8], c[9], c[10], c[11], c[14], c[15]);
    if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)cb_crt, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, c, sizeof c);
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)cb_crt, 0);
    util_pass(ps_present, bb_rtv, NULL, vx, vy, vw, vh, ds_off, NULL, rt_srv[idx], smp_point, NULL, p, NULL, NULL);
    /* the same draw again with the CRT shaders and their buffer (util_pass set the target, viewport and state) */
    {
        ID3D11ShaderResourceView *srvs[2] = { NULL, rt_srv[idx] };
        ID3D11DeviceContext_VSSetShader(ctx, vs_crt, NULL, 0);
        ID3D11DeviceContext_PSSetShader(ctx, ps_crt, NULL, 0);
        ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cb_crt);
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, srvs);
        ID3D11DeviceContext_Draw(ctx, 3, 0);
        srvs[1] = NULL;
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, srvs);
        ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cb_util);
    }
}

#if NFS2_DEBUG
/* Debug build only (29 Nov 2026, jayyanz): each debug key's new setting shown at the top left of the screen
 * for 3 seconds, so a toggle can be confirmed without the log. Drawn with GDI into a small texture when the
 * text changes, then blended over the presented picture after any screenshot (screenshots never show it). */
static char osd_text[160];
static DWORD osd_until;
static int osd_dirty, osd_w, osd_h, osd_out_h;
static ID3D11Texture2D *osd_tex;
static ID3D11ShaderResourceView *osd_srv;
static ID3D11BlendState *osd_bs;

static void osd_release(void) { REL(osd_srv); REL(osd_tex); REL(osd_bs); osd_w = osd_h = 0; }

static void dbg_note(const char *fmt, ...)
{
    char line[256];
    const char *t;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    glog("%s", line);
    t = strncmp(line, "debug key ", 10) == 0 ? line + 10 : line;
    snprintf(osd_text, sizeof osd_text, "%s", t);
    osd_until = GetTickCount() + 3000;
    osd_dirty = 1;
}

static int osd_build(int out_h)
{
    HDC dc;
    HFONT f, of;
    HBITMAP bm, ob;
    BITMAPINFO bi;
    uint32_t *px;
    SIZE sz;
    int fh = out_h / 28 < 16 ? 16 : out_h / 28, pad = fh / 3, w, h, i, ok = 0;
    D3D11_TEXTURE2D_DESC td;
    D3D11_SUBRESOURCE_DATA sd;
    REL(osd_srv); REL(osd_tex);
    dc = CreateCompatibleDC(NULL);
    if (!dc) return 0;
    f = CreateFontA(-fh, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI");
    of = (HFONT)SelectObject(dc, f);
    GetTextExtentPoint32A(dc, osd_text, (int)strlen(osd_text), &sz);
    w = sz.cx + 2 * pad; h = sz.cy + 2 * pad;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    if (bm) {
        ob = (HBITMAP)SelectObject(dc, bm);
        memset(px, 0, (size_t)w * h * 4);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        TextOutA(dc, pad, pad, osd_text, (int)strlen(osd_text));
        GdiFlush();
        for (i = 0; i < w * h; i++) {   /* white text over a 65% black box, premultiplied alpha */
            uint32_t c = px[i] & 0xff, a = c + ((255 - c) * 166) / 255;
            px[i] = (a << 24) | (c << 16) | (c << 8) | c;
        }
        memset(&td, 0, sizeof td);
        td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        sd.pSysMem = px; sd.SysMemPitch = w * 4; sd.SysMemSlicePitch = 0;
        if (SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &td, &sd, &osd_tex)) &&
            SUCCEEDED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)osd_tex, NULL, &osd_srv))) ok = 1;
        SelectObject(dc, ob); DeleteObject(bm);
    }
    SelectObject(dc, of); DeleteObject(f); DeleteDC(dc);
    osd_w = w; osd_h = h; osd_out_h = out_h;
    if (!osd_bs) {
        D3D11_BLEND_DESC b;
        memset(&b, 0, sizeof b);
        b.RenderTarget[0].BlendEnable = TRUE;
        b.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; b.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        b.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(ID3D11Device_CreateBlendState(dev, &b, &osd_bs))) osd_bs = NULL;
    }
    return ok && osd_bs;
}

/* over the back buffer, at the top left of the picture area (vx, vy) */
static void osd_draw(int vx, int vy, int out_h)
{
    int m;
    if (!osd_text[0] || (int)(GetTickCount() - osd_until) >= 0) return;
    if ((osd_dirty || out_h != osd_out_h || !osd_srv) && !osd_build(out_h)) { osd_dirty = 0; osd_until = GetTickCount(); return; }
    osd_dirty = 0;
    m = out_h / 40;
    util_bs = osd_bs;
    util_pass(ps_overlay, bb_rtv, NULL, vx + m, vy + m, osd_w, osd_h, ds_off, NULL, osd_srv, smp_point, NULL, NULL, NULL, NULL);
    util_bs = NULL;
}
#endif

/* The options menu changed a setting (Release 9; gl_api.c nfs2glide_setting, called on the game's thread,
 * which is also the drawing thread): lay the picture out again, pace again or switch the window, as the
 * Release 7 debug keys and Alt+Enter do. Returns 0 if the change could not be made (the caller puts the
 * old value back). */
int d3d_setting_applied(int id)
{
    switch (id) {
    case MS_WINDOWED: case MS_WINDOW_W:
        win_apply_window();
        return 1;
    case MS_CRT:
        if (G.cfg_crt && !crt_create()) return 0;
        /* fall through */
    case MS_WIDESCREEN: case MS_RENDER_H: case MS_INT_SCALE:
        if (!dev) return 1;             /* not open yet: used when the screen opens */
        resize_targets(); compute_view();
        return 1;
    case MS_VSYNC: case MS_FRAME_LIMIT:
        if (G.hwnd) choose_sync(MonitorFromWindow(G.hwnd, MONITOR_DEFAULTTONEAREST));
        return 1;
    case MS_FOG:
        G.cb.inv[3] = G.cfg_fog ? G.fog_mode_game : 0;   /* from the next frame */
        G.dirty = 1;
        return 1;
    }
    return 1;   /* read where it is used (each frame, view or race) */
}

#if NFS2_DEBUG
/* Debug build only (Release 7 test aid, 28 Nov 2026): Ctrl+Shift+1 to 7 switch the Release 7
 * settings during a run, each logged, so one run covers them all; the normal build reads nfs2glide.ini only.
 *   1 VSync 0, 1, 2   2 FrameLimit 60, 64   3 RenderHeight 0, 480, 960, 1440   4 CRT off, on
 *   5 Anisotropic 0, 8, 16   6 FieldOfView 90, 110, 70   7 CockpitView cropped, 4:3
 *   8 TrackDetail 0, 1   9 CarDetail 0, 1   0 DrawDistance 1.0, 1.5, 2.0
 *   M MirrorDetail 0, 1   B MirrorDistance 1.0, 2.5, 5.0, 10.0   F Fog 1, 0 (Release 8)
 * A RenderHeight or CRT change lays the picture out again at once (as Page Up does); the cockpit mirror's
 * place follows a CockpitView change at the next race load. */
static void dbg_setting_key(int n)
{
    static const int rh[] = { 0, 480, 960, 1440 }, an[] = { 0, 8, 16 }, fv[] = { 90, 110, 70 };
    int i;
    switch (n) {
    case 1:
        G.cfg_vsync = (G.cfg_vsync + 1) % 3;
        dbg_note("debug key Ctrl+Shift+1: VSync=%d", G.cfg_vsync);
        choose_sync(MonitorFromWindow(G.hwnd, MONITOR_DEFAULTTONEAREST));
        break;
    case 2:
        G.cfg_fps_limit = G.cfg_fps_limit == 64 ? 60 : 64;
        dbg_note("debug key Ctrl+Shift+2: FrameLimit=%d", G.cfg_fps_limit);
        choose_sync(MonitorFromWindow(G.hwnd, MONITOR_DEFAULTTONEAREST));
        break;
    case 3:
        for (i = 0; i < 4 && rh[i] != G.cfg_render_h; i++) ;
        G.cfg_render_h = rh[(i + 1) % 4];
        resize_targets(); compute_view();
        dbg_note("debug key Ctrl+Shift+3: RenderHeight=%d, render target %dx%d", G.cfg_render_h, G.rt_w, G.rt_h);
        break;
    case 4:
        G.cfg_crt = !G.cfg_crt;
        if (G.cfg_crt && !crt_create()) break;
        resize_targets(); compute_view();
        dbg_note("debug key Ctrl+Shift+4: CRT=%d (%s), render target %dx%d", G.cfg_crt, G.cfg_crt ? "on" : "off", G.rt_w, G.rt_h);
        break;
    case 5:
        for (i = 0; i < 3 && an[i] != G.cfg_aniso; i++) ;
        G.cfg_aniso = an[(i + 1) % 3];
        dbg_note("debug key Ctrl+Shift+5: Anisotropic=%d", G.cfg_aniso);
        break;
    case 6:
        for (i = 0; i < 3 && fv[i] != G.cfg_fov; i++) ;
        G.cfg_fov = fv[(i + 1) % 3];
        dbg_note("debug key Ctrl+Shift+6: FieldOfView=%d (from the next frame's projection)", G.cfg_fov);
        break;
    case 7:
        G.cfg_ck43 = !G.cfg_ck43;
        dbg_note("debug key Ctrl+Shift+7: CockpitView=%s (mirror place from the next race load)", G.cfg_ck43 ? "4:3" : "cropped");
        break;
    case 8:
        G.cfg_track_detail = !G.cfg_track_detail;
        dbg_note("debug key Ctrl+Shift+8: TrackDetail=%d (%s)", G.cfg_track_detail, G.cfg_track_detail ? "on" : "off");
        break;
    case 9:
        G.cfg_car_detail = !G.cfg_car_detail;
        dbg_note("debug key Ctrl+Shift+9: CarDetail=%d (%s)", G.cfg_car_detail, G.cfg_car_detail ? "on" : "off");
        break;
    case 0:
        G.cfg_draw_distance = G.cfg_draw_distance >= 200 ? 100 : G.cfg_draw_distance >= 150 ? 200 : 150;
        dbg_note("debug key Ctrl+Shift+0: DrawDistance=%d.%02d", G.cfg_draw_distance / 100, G.cfg_draw_distance % 100);
        break;
    case 'M':
        G.cfg_mirror_detail = !G.cfg_mirror_detail;
        dbg_note("debug key Ctrl+Shift+M: MirrorDetail=%d (%s)", G.cfg_mirror_detail, G.cfg_mirror_detail ? "as the main view" : "the game's");
        break;
    case 'F':
        G.cfg_fog = !G.cfg_fog;
        G.cb.inv[3] = G.cfg_fog ? G.fog_mode_game : 0;   /* from the next frame (the frame is finished here) */
        G.dirty = 1;
        dbg_note("debug key Ctrl+Shift+F: Fog=%d (%s)", G.cfg_fog, G.cfg_fog ? "the game's fog" : "no fog");
        break;
    case 'B':
        G.cfg_mirror_distance = G.cfg_mirror_distance >= 1000 ? 100 : G.cfg_mirror_distance >= 500 ? 1000 : G.cfg_mirror_distance >= 250 ? 500 : 250;
        dbg_note("debug key Ctrl+Shift+B: MirrorDistance=%d.%02d", G.cfg_mirror_distance / 100, G.cfg_mirror_distance % 100);
        break;
    }
}

static void dbg_setting_keys(void)
{
    static int was[13];
    static const int extra[3] = { 'M', 'B', 'F' };
    int k, mod, down;
    if (GetForegroundWindow() != G.hwnd) { memset(was, 0, sizeof was); return; }
    mod = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000);
    for (k = 0; k < 13; k++) {
        int key = k < 10 ? '0' + k : extra[k - 10];
        down = mod && (GetAsyncKeyState(key) & 0x8000);
        if (down && !was[k]) dbg_setting_key(k < 10 ? k : key);
        was[k] = down;
    }
}
#endif

static void present_rt(int idx, int sync)
{
    static const float black[4] = { 0, 0, 0, 1 };
    float p[4] = { 0, 1, 1, 0 };
    float gamma = (G.gamma > 0.1f ? G.gamma : 1.0f) * G.cfg_gamma;
    int vx = G.view_x, vy = G.view_y, vw = G.view_w, vh = G.view_h;
    HRESULT hr;
    p[1] = 1.0f / gamma;
    track_client_size();
#if NFS2_DEBUG
    {   /* Page Up (debug): next test screen shape */
        static int was;
        int down = (GetAsyncKeyState(VK_PRIOR) & 0x8000) != 0;
        if (down && !was && GetForegroundWindow() == G.hwnd) {
            test_asp_i = (test_asp_i + 1) % (int)(sizeof test_asp / sizeof test_asp[0]);
            resize_targets();
            compute_view();
            dbg_note("test screen shape (Page Up): %s, render target %dx%d", test_asp_name[test_asp_i], G.rt_w, G.rt_h);
        }
        was = down;
    }
    dbg_setting_keys();
#endif
    vx = G.view_x; vy = G.view_y; vw = G.view_w; vh = G.view_h;
    if (G.wide && G.shown_wide) picture_area(G.out_w, G.out_h, &vx, &vy, &vw, &vh);   /* a race: the whole width */
    else if (G.wide) { p[2] = G.box_k; p[3] = (float)G.box_x / G.rt_w; }           /* menus: the 4:3 box, black side bars */
    if (G.cfg_int_scale) {                 /* IntegerScale: the largest whole multiple of the source that fits */
        int sw = (G.wide && !G.shown_wide) ? G.box_w : G.rt_w, sh = G.rt_h, k;
        k = vw / sw < vh / sh ? vw / sw : vh / sh;
        if (k >= 1) { vx += (vw - sw * k) / 2; vy += (vh - sh * k) / 2; vw = sw * k; vh = sh * k; }
    }
    ID3D11DeviceContext_ClearRenderTargetView(ctx, bb_rtv, black);
    if (ps_crt && G.cfg_crt) crt_pass(idx, vx, vy, vw, vh, p);
    else util_pass(ps_present, bb_rtv, NULL, vx, vy, vw, vh, ds_off, NULL, rt_srv[idx],
                   G.cfg_linear && !G.cfg_int_scale ? smp_linear : smp_point, NULL, p, NULL, NULL);
    present_count++;
    if (NFS2_DEBUG && G.cfg_dump_frame && (present_count == (uint32_t)G.cfg_dump_frame ||
                             (G.cfg_dump_frame < 0 && present_count % (uint32_t)(-G.cfg_dump_frame) == 0)))
        dump_backbuffer();
    if (shot_wanted(G.hwnd)) shot_take(dev, ctx, bb_tex, vx, vy, vw, vh);
#if NFS2_DEBUG
    osd_draw(vx, vy, vh);
#endif
    /* VSync=0 and 2: present at once; tearing must be allowed for that in a borderless flip-model window */
    hr = IDXGISwapChain_Present(sc, sync, sync == 0 && G.cfg_vsync != 1 && G.tearing_ok ? DXGI_PRESENT_ALLOW_TEARING : 0);
    if (FAILED(hr)) {
        static int n;
        if (n++ < 5) glog("Present failed (0x%08lx)", (unsigned long)hr);
    }
    G.last_present_ms = gnow_ms();
    /* the swap chain unbinds the back buffer on flip: Glide state must be re-applied */
    G.dirty = 1;
}

static void pace(int interval)
{
    double frame, target, now;
    if (!G.own_pacing || G.cfg_fps_limit <= 0 || interval <= 0) return;
    frame = 1000.0 / G.cfg_fps_limit * interval;
    target = G.last_swap_ms + frame;
    now = gnow_ms();
    if (now < target) {
        double left = target - now;
        if (left > 2.0) Sleep((DWORD)(left - 1.5));
        while (gnow_ms() < target) YieldProcessor();
        G.last_swap_ms = target;
    } else {
        /* running late: do not try to catch up with a burst of frames */
        G.last_swap_ms = (now - target > frame) ? now : target;
    }
}

void d3d_swap(int interval)
{
    if (!ctx) return;
    win_poll_keys();                                /* Alt+Enter in a race (gl_win.c) */
    d3d_flush();
    pace(interval);
    box_have = box_saved = 0;                       /* the mirror box's picture is per frame */
    G.shown_wide = G.frame_wide; G.ck_frame = 0;    /* the frame now shown had the main view in it */
    G.frame_wide = 0;
    present_rt(1 - front_idx, interval > 0 ? G.sync_interval : 0);
    /* the back buffer becomes the front buffer */
    front_idx = 1 - front_idx;
    {
        uint16_t *t = G.shadow[0]; G.shadow[0] = G.shadow[1]; G.shadow[1] = t;
        int g = G.gpu_newer[0]; G.gpu_newer[0] = G.gpu_newer[1]; G.gpu_newer[1] = g;
    }
    G.front_dirty = 0;
    G.frame++;
    G.dirty = 1;
}

/* Front buffer flush thread. When the game draws into the Glide front buffer
 * (menus: LFB writes or triangles to the front), the image is shown at most
 * once per frame period; an update arriving sooner was left waiting for the
 * game's next Glide call. On screens that draw once and then sit (the
 * starting line-up cards, for one) the last update could stay hidden for
 * seconds while the game polled input without calling Glide. This thread
 * shows any such waiting update one frame period after the last present. */
static HANDLE ff_thread;
static volatile LONG ff_stop;
static long ff_late;
static DWORD WINAPI front_flush_thread(LPVOID arg)
{
    (void)arg;
    while (!ff_stop) {
        Sleep(4);
        if (!G.front_dirty || !ctx) continue;
        if (!TryEnterCriticalSection(&g_lock)) continue;
        if (ctx && G.front_dirty && G.open) {
            double period = G.cfg_fps_limit > 0 ? 1000.0 / G.cfg_fps_limit : 16.7;
            if (gnow_ms() - G.last_present_ms >= period) {
                d3d_present_front_if_needed(1);
                if (ff_late++ < 20) glog("front buffer: waiting update shown by the flush thread");
            }
        }
        LeaveCriticalSection(&g_lock);
    }
    return 0;
}

static void front_flush_start(void)
{
    if (ff_thread) return;
    ff_stop = 0;
    ff_late = 0;
    ff_thread = CreateThread(NULL, 0, front_flush_thread, NULL, 0, NULL);
}

static void front_flush_stop(void)
{
    if (!ff_thread) return;
    ff_stop = 1;
    WaitForSingleObject(ff_thread, 1000);
    CloseHandle(ff_thread);
    ff_thread = NULL;
    glog("front buffer: %ld waiting update(s) shown by the flush thread", ff_late);
}

void d3d_present_front_if_needed(int force)
{
    double now;
    if (!ctx || !G.front_dirty) return;
    now = gnow_ms();
    /* menus update the front buffer through the LFB about 60 times a second;
     * show the latest image at most once per frame period, without waiting for vsync */
    if (!force && G.cfg_fps_limit > 0 && now - G.last_present_ms < 1000.0 / G.cfg_fps_limit - 1.0) return;
    d3d_flush();
    present_rt(front_idx, 0);
    G.front_dirty = 0;
}

/* ------------------------------------------------------------------------- */
/* palettes                                                                  */
/* ------------------------------------------------------------------------- */
int d3d_palette_row(const FxU32 *pal)
{
    uint64_t h = 1469598103934665603ULL;
    int i, row;
    uint32_t rgba[256];
    D3D11_BOX box;
    if (!ctx) return 0;
    for (i = 0; i < 256; i++) { h ^= pal[i] & 0xFFFFFF; h *= 1099511628211ULL; }
    for (i = 0; i < pal_next; i++) if (pal_map[i].used && pal_map[i].hash == h) return i;
    if (pal_next == PAL_ROWS) {
        /* atlas full: everything queued may still reference old rows */
        d3d_flush();
        memset(pal_map, 0, sizeof pal_map);
        pal_next = 0;
    }
    row = pal_next++;
    pal_map[row].hash = h;
    pal_map[row].used = 1;
    for (i = 0; i < 256; i++) {
        FxU32 p = pal[i];   /* 0x00RRGGBB */
        rgba[i] = ((p >> 16) & 255) | (p & 0xFF00) | ((p & 255) << 16) | 0xFF000000u;
    }
    box.left = 0; box.right = 256; box.top = row; box.bottom = row + 1; box.front = 0; box.back = 1;
    ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)pal_tex, 0, &box, rgba, 1024, 0);
    return row;
}

/* ------------------------------------------------------------------------- */
/* textures                                                                  */
/* ------------------------------------------------------------------------- */
static uint32_t rgba(int r, int g, int b, int a) { return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24); }

static void convert_level(const uint8_t *src, int n, FxI32 fmt, uint32_t *dst32, uint16_t *dst16)
{
    int i;
    for (i = 0; i < n; i++) {
        uint32_t v;
        switch (fmt) {
        case GR_TEXFMT_P_8: dst16[i] = (uint16_t)(src[i] | 0xFF00); break;
        case GR_TEXFMT_AP_88: v = ((const uint16_t *)src)[i]; dst16[i] = (uint16_t)v; break; /* lo = index, hi = alpha */
        case GR_TEXFMT_RGB_332: v = src[i];
            dst32[i] = rgba(((v >> 5) & 7) * 255 / 7, ((v >> 2) & 7) * 255 / 7, (v & 3) * 255 / 3, 255); break;
        case GR_TEXFMT_ALPHA_8: v = src[i]; dst32[i] = rgba(v, v, v, v); break;
        case GR_TEXFMT_INTENSITY_8: v = src[i]; dst32[i] = rgba(v, v, v, 255); break;
        case GR_TEXFMT_ALPHA_INTENSITY_44: v = src[i];
            dst32[i] = rgba((v & 15) * 17, (v & 15) * 17, (v & 15) * 17, (v >> 4) * 17); break;
        case GR_TEXFMT_ARGB_8332: v = ((const uint16_t *)src)[i];
            dst32[i] = rgba(((v >> 5) & 7) * 255 / 7, ((v >> 2) & 7) * 255 / 7, (v & 3) * 255 / 3, v >> 8); break;
        case GR_TEXFMT_RGB_565: v = ((const uint16_t *)src)[i];
            dst32[i] = rgba(((v >> 11) & 31) * 255 / 31, ((v >> 5) & 63) * 255 / 63, (v & 31) * 255 / 31, 255); break;
        case GR_TEXFMT_ARGB_1555: v = ((const uint16_t *)src)[i];
            dst32[i] = rgba(((v >> 10) & 31) * 255 / 31, ((v >> 5) & 31) * 255 / 31, (v & 31) * 255 / 31, (v & 0x8000) ? 255 : 0); break;
        case GR_TEXFMT_ARGB_4444: v = ((const uint16_t *)src)[i];
            dst32[i] = rgba(((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, (v >> 12) * 17); break;
        case GR_TEXFMT_ALPHA_INTENSITY_88: v = ((const uint16_t *)src)[i];
            dst32[i] = rgba(v & 255, v & 255, v & 255, v >> 8); break;
        default: dst32[i] = rgba(128, 128, 128, 255); break;   /* YIQ formats: not supported yet */
        }
    }
}

static int build_texture(TexEntry *e)
{
    D3D11_TEXTURE2D_DESC d;
    D3D11_SUBRESOURCE_DATA init[9];
    void *bufs[9];
    const uint8_t *mem = G.tmu_mem[e->tmu] + e->addr;
    int L, pal = (e->format == GR_TEXFMT_P_8 || e->format == GR_TEXFMT_AP_88);
    int ok;
    FxU32 off = 0;
    static int logged_fmt[16];
    if (!pal && (e->format == GR_TEXFMT_YIQ_422 || e->format == GR_TEXFMT_AYIQ_8422) && !logged_fmt[e->format]++)
        glog("texture format %ld (YIQ) is not supported yet: drawn grey", (long)e->format);
    for (L = 0; L < e->levels; L++) {
        int w, h;
        tex_dims(e->largeLod + L, e->aspect, &w, &h);
        bufs[L] = HeapAlloc(GetProcessHeap(), 0, (size_t)w * h * 4);
        if (!bufs[L]) { while (L--) HeapFree(GetProcessHeap(), 0, bufs[L]); return 0; }
        convert_level(mem + off, w * h, e->format, (uint32_t *)bufs[L], (uint16_t *)bufs[L]);
        init[L].pSysMem = bufs[L];
        init[L].SysMemPitch = w * (pal ? 2 : 4);
        init[L].SysMemSlicePitch = 0;
        off += tex_level_bytes(w, h, e->format);
    }
    memset(&d, 0, sizeof d);
    d.Width = e->width; d.Height = e->height; d.MipLevels = e->levels; d.ArraySize = 1;
    d.Format = pal ? DXGI_FORMAT_R8G8_UINT : DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ok = SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &d, init, &e->tex)) &&
         SUCCEEDED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)e->tex, NULL, &e->srv));
    for (L = 0; L < e->levels; L++) HeapFree(GetProcessHeap(), 0, bufs[L]);
    e->kind = pal ? (e->format == GR_TEXFMT_AP_88 ? 3 : 2) : 1;
    e->valid = ok;
    return ok;
}

void d3d_tex_invalidate(int tmu, FxU32 addr, FxU32 size)
{
    int i;
    for (i = 0; i < tex_count; i++) {
        TexEntry *e = tex_list[i];
        if (e->tmu == tmu && e->valid && e->addr < addr + size && addr < e->addr + e->size) {
            if (G.bound[tmu] == e) { d3d_flush(); G.bound[tmu] = NULL; G.dirty = 1; }
            REL(e->srv);
            REL(e->tex);
            e->valid = 0;
        }
    }
}

TexEntry *d3d_tex_get(int tmu, FxU32 addr, const GrTexInfo *info)
{
    TexEntry *e = NULL, *free_slot = NULL;
    int i;
    if (!dev) return NULL;
    tex_clock++;
    for (i = 0; i < tex_count; i++) {
        TexEntry *t = tex_list[i];
        if (t->tmu == tmu && t->addr == addr) {
            if (t->valid && t->smallLod == info->smallLod && t->largeLod == info->largeLod &&
                t->aspect == info->aspectRatio && t->format == info->format) {
                t->last_used = tex_clock;
                return t;
            }
            e = t;
            break;
        }
        if (!t->valid && !free_slot) free_slot = t;
    }
    if (!e) e = free_slot;
    if (!e) {
        if (tex_count == tex_cap) {
            int ncap = tex_cap ? tex_cap * 2 : 256;
            TexEntry **nl = (TexEntry **)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(TexEntry *) * ncap);
            if (!nl) return NULL;
            if (tex_list) { memcpy(nl, tex_list, sizeof(TexEntry *) * tex_count); HeapFree(GetProcessHeap(), 0, tex_list); }
            tex_list = nl;
            tex_cap = ncap;
        }
        e = (TexEntry *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(TexEntry));
        if (!e) return NULL;
        tex_list[tex_count++] = e;
    }
    if (G.bound[tmu] == e) { d3d_flush(); G.bound[tmu] = NULL; G.dirty = 1; }
    REL(e->srv);
    REL(e->tex);
    e->tmu = tmu;
    e->addr = addr;
    e->smallLod = info->smallLod;
    e->largeLod = info->largeLod;
    e->aspect = info->aspectRatio;
    e->format = info->format;
    tex_dims(info->largeLod, info->aspectRatio, &e->width, &e->height);
    e->levels = info->smallLod - info->largeLod + 1;
    if (e->levels < 1 || e->levels > 9) e->levels = 1;
    e->size = tex_mem_required(info->smallLod, info->largeLod, info->aspectRatio, info->format);
    e->last_used = tex_clock;
    if (addr + e->size > TMU_MEM_SIZE || !build_texture(e)) { e->valid = 0; return NULL; }
    return e;
}
