/*
 * nfs2glide.dll (ultnfs2se) - Glide 2.x API, state tracking and batching.
 * Ported from jayyanz's ultnbalive98 glide2x (NBA Live 98), 30 Oct 2026.
 *
 * Every exported Glide function takes g_lock (the game calls Glide from more
 * than one thread: grSstWinOpen on its window thread, rendering on the main
 * thread). Draw calls convert Glide vertices into GVtx and hand them to the
 * D3D11 backend in batches; state changes mark the batch dirty.
 * Functions the game never calls are generated as stubs (gl_stubs.c).
 */
#include "gl_internal.h"
#include "../menu_settings.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>

GState G;
CRITICAL_SECTION g_lock;
static HANDLE g_logf = INVALID_HANDLE_VALUE;
static LARGE_INTEGER g_qpf, g_qpc0;
static HMODULE g_self;
static char g_dir[MAX_PATH];

#define LOCK() (WATCH_CALL(), EnterCriticalSection(&g_lock))
#define UNLOCK() LeaveCriticalSection(&g_lock)

/* ------------------------------------------------------------------------- */
/* logging and config                                                        */
/* ------------------------------------------------------------------------- */
double gnow_ms(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - g_qpc0.QuadPart) * 1000.0 / (double)g_qpf.QuadPart;
}

void glog(const char *fmt, ...)
{
    char buf[1024];
    int n;
    va_list ap;
    DWORD w;
    if (g_logf == INVALID_HANDLE_VALUE) return;
    n = _snprintf(buf, 32, "[%9.1f ms] ", gnow_ms());
    va_start(ap, fmt);
    n += _vsnprintf(buf + n, sizeof buf - n - 3, fmt, ap);
    va_end(ap);
    if (n < 0 || n > (int)sizeof buf - 3) n = (int)sizeof buf - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';
    WriteFile(g_logf, buf, (DWORD)n, &w, NULL);
}

void gl_dir_w(wchar_t *out, int n)
{
    if (!MultiByteToWideChar(CP_ACP, 0, g_dir, -1, out, n)) out[0] = 0;
}

static int cfg_int(const char *ini, const char *key, int def)
{
    return (int)GetPrivateProfileIntA("glide", key, def, ini);
}

/* Settings. Defaults: borderless full screen covering the monitor, the game drawn 4:3 at the
 * largest size that fits (1440x1080 on a 1920x1080 desktop), vsync on, at most 60 frames a second.
 * Every build reads nfs2glide.ini [glide] next to the DLL:
 *   Windowed=1      a normal window (for debugging), client size Width x Height (default 1280x960)
 *   VSync=0         vsync off (tearing allowed where Windows offers it), own frame pacing only
 *   VSync=2         variable refresh (G-Sync, FreeSync): own frame pacing, the screen follows each frame
 *   FrameLimit=60   frames a second at most: 60 (default) or 64 (the game's own rate, its most)
 *   RenderHeight=0  the height the game is drawn at (0: the screen's; 480 the game's own), scaled to the screen
 *   Anisotropic=8   sharper stretched textures in the 3D view (0 off, 2 to 16)
 *   CRT=1           CRT filter (Hyllian's, MIT) on the 480-line picture; IntegerScale=1 whole multiples only
 * The debug build also reads the other overrides below. */
static void load_config(void)
{
    char ini[MAX_PATH], buf[32];
    _snprintf(ini, sizeof ini, "%snfs2glide.ini", g_dir);
    G.cfg_width = 0; G.cfg_height = 0;      /* 0 = the 4:3 part of the desktop */
    G.cfg_windowed = 0;                    /* borderless full screen at the desktop resolution */
    G.cfg_vsync = 1;                       /* vsync on (see d3d_open for refresh rates above 60 Hz) */
    G.cfg_fps_limit = 60;
    G.cfg_linear = 1;                      /* final upscale filter */
    G.cfg_menu_linear = 1;                 /* LFB images (splash, mirror) scaled with filtering */
    G.cfg_cull_invert = 0;
    G.cfg_log = NFS2_DEBUG;
    G.cfg_dump_frame = 0;
    G.cfg_hud_clamp = 1;                   /* no outlines round HUD pictures at high resolution (hud_clamp) */
    G.cfg_gamma = 1.0f;
    G.cfg_wide = cfg_int(ini, "Widescreen", 1) != 0;   /* Widescreen=0: the 4:3 picture on any screen */
    GetPrivateProfileStringA("glide", "HudScale", "1.0", buf, sizeof buf, ini);
    G.cfg_hud_scale = (float)atof(buf);                /* HudScale: 0.25 to 2.0, 1.0 the original size */
    if (G.cfg_hud_scale < 0.25f || G.cfg_hud_scale > 2.0f) G.cfg_hud_scale = 1.0f;
    GetPrivateProfileStringA("glide", "CockpitView", "cropped", buf, sizeof buf, ini);
    G.cfg_ck43 = !strcmp(buf, "4:3") || !strcmp(buf, "43");   /* CockpitView: cropped (default) or 4:3 (jayyanz, 28 Nov 2026) */
    G.cfg_mirror_drop = cfg_int(ini, "MirrorBelowHud", 1) != 0;   /* per car in glide2x.dll (jayyanz, 26 Nov 2026) */
    G.cfg_ck_raise = 100;                  /* 100 for every car (jayyanz, 22 Nov 2026); CockpitRaise: debug only */
    G.cfg_windowed = cfg_int(ini, "Windowed", 0) != 0;
    G.cfg_vsync = cfg_int(ini, "VSync", 1);       /* 0 off, 1 on (as v6), 2 variable refresh */
    /* FrameLimit (Release 7, jayyanz 28 Nov 2026): 60 the default (as v6), or 64, the most the game makes
     * (64 simulation steps a second, a picture after nearly each); more would only repeat pictures */
    G.cfg_fps_limit = cfg_int(ini, "FrameLimit", 60);
    if (G.cfg_fps_limit > 64) G.cfg_fps_limit = 64;
    if (G.cfg_fps_limit < 30) G.cfg_fps_limit = 60;
    /* RenderHeight (Release 7): the height the game is drawn at, then scaled to the screen; 0 (default) the
     * screen's own; 480 the game's own resolution; any height from 480 up */
    G.cfg_render_h = cfg_int(ini, "RenderHeight", 0);
    if (G.cfg_render_h < FB_H) G.cfg_render_h = 0;
    /* CRT=1 (Release 7): Hyllian's CRT filter (crt_hyllian.h, MIT) on the 480-line picture (RenderHeight
     * 480 unless set). IntegerScale=1: the picture scaled by whole multiples only, sharp pixels. The Crt*
     * values are for tuning the look and are read by every build; absent or empty keeps the defaults (the shader's own). */
    /* Anisotropic (Release 7): 0 off (default), or 2 to 16 samples along stretched textures in the main 3D
     * view; 2D art, HUD, map and the cockpit are never filtered this way */
    G.cfg_aniso = cfg_int(ini, "Anisotropic", 0);
    if (G.cfg_aniso < 2) G.cfg_aniso = 0;
    if (G.cfg_aniso > 16) G.cfg_aniso = 16;
    G.cfg_fov = cfg_int(ini, "FieldOfView", 90);          /* across a 4:3 picture; the game's is 90 */
    if (G.cfg_fov < 70 || G.cfg_fov > 110) G.cfg_fov = 90;
    /* TrackDetail=1, CarDetail=1 (Release 8): the track's high-detail pieces and every car's full model at
     * every distance; 0 (default) the game's own levels of detail */
    /* Fog (a release setting from Release 8; debug only before): 1 (default) the game's
     * own table fog, as on a Voodoo, and our night fog; 0 no fog at all, day or night */
    G.cfg_fog = cfg_int(ini, "Fog", 1) != 0;
    G.cfg_track_detail = cfg_int(ini, "TrackDetail", 0) != 0;
    G.cfg_night = cfg_int(ini, "Night", 0) != 0;      /* Night (Release 9): the location page's night setting */
    G.cfg_car_detail = cfg_int(ini, "CarDetail", 0) != 0;
    /* DrawDistance (Release 8): the game's track draw distance (500 units, 200 at night) times 1.0 to 2.0, one
     * player only; 2.0 by default, 1.0 the game's own */
    {
        char dd[16];
        double v;
        GetPrivateProfileStringA("glide", "DrawDistance", "2.0", dd, sizeof dd, ini);
        v = atof(dd);
        if (!(v >= 1.0)) v = 1.0;
        if (v > 2.0) v = 2.0;
        G.cfg_draw_distance = (int)(v * 100.0 + 0.5);
    }
    /* MirrorDetail, MirrorDistance (Release 8): the rear-view mirror's track detail
     * (0 the game's: always the lowest; 1 as the main view, TrackDetail included) and distance (the game's
     * 100 units times 1.0 to 10.0, never further than the main view); both default to the game's own */
    G.cfg_mirror_detail = cfg_int(ini, "MirrorDetail", 0) != 0;
    {
        char md[16];
        double v;
        GetPrivateProfileStringA("glide", "MirrorDistance", "1.0", md, sizeof md, ini);
        v = atof(md);
        if (!(v >= 1.0)) v = 1.0;
        if (v > 10.0) v = 10.0;
        G.cfg_mirror_distance = (int)(v * 100.0 + 0.5);
    }
    G.cfg_crt = cfg_int(ini, "CRT", 0) != 0;
    G.cfg_int_scale = cfg_int(ini, "IntegerScale", 0) != 0;
    {
        static const char *const k[9] = { "CrtMask", "CrtScanlines", "CrtBeamMin", "CrtBeamMax", "CrtBoost",
                                          "CrtGammaIn", "CrtGammaOut", "CrtLayout", "CrtFilter" };
        static const float def[9] = { 0.55f, 0.85f, 0.95f, 1.30f, 2.50f, 2.4f, 2.0f, -1.0f, 0.0f };
        int i;
        for (i = 0; i < 9; i++) {
            GetPrivateProfileStringA("glide", k[i], "", buf, sizeof buf, ini);
            G.crt_p[i] = buf[0] ? (float)atof(buf) : def[i];
        }
    }
    if (G.cfg_vsync < 0 || G.cfg_vsync > 2) G.cfg_vsync = 1;
    if (G.cfg_windowed) {                  /* window size; full screen always uses the desktop */
        G.cfg_width = cfg_int(ini, "Width", 0);
        G.cfg_height = cfg_int(ini, "Height", 0);
    }
    /* Safe mode (Release 9): Shift held while the game starts gives this run the default
     * display settings (borderless full screen, widescreen on, the screen's height, vsync on), in case the
     * saved ones cannot be shown; nfs2glide.ini is not changed */
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) {
        G.safe_mode = 1;
        G.cfg_windowed = 0; G.cfg_width = 0; G.cfg_height = 0;
        G.cfg_wide = 1; G.cfg_render_h = 0; G.cfg_vsync = 1;
    }
    if (!NFS2_DEBUG) return;
    /* Width and Height are the window size only, in every build (full screen always uses the
     * desktop's 4:3 size). */
    G.cfg_ck_raise = cfg_int(ini, "CockpitRaise", 100);   /* eye position in the cropped cockpit (debug) */
    if (G.cfg_ck_raise < 0) G.cfg_ck_raise = 0;
    if (G.cfg_ck_raise > 100) G.cfg_ck_raise = 100;
    G.cfg_linear = cfg_int(ini, "LinearScaling", 1);
    G.cfg_menu_linear = cfg_int(ini, "LinearLfb", 1);
    G.cfg_cull_invert = cfg_int(ini, "CullInvert", 0);
    G.cfg_log = cfg_int(ini, "Log", 1);
    G.cfg_dump_frame = cfg_int(ini, "DumpFrame", 0);
    G.cfg_hud_clamp = cfg_int(ini, "HudClamp", 1);   /* HudClamp=0: as before, for comparisons */
    GetPrivateProfileStringA("glide", "Gamma", "1.0", buf, sizeof buf, ini);
    G.cfg_gamma = (float)atof(buf);
    if (G.cfg_gamma <= 0.1f || G.cfg_gamma > 5.0f) G.cfg_gamma = 1.0f;
}

/* ------------------------------------------------------------------------- */
/* texture helpers                                                           */
/* ------------------------------------------------------------------------- */
void tex_dims(FxI32 lod, FxI32 aspect, int *w, int *h)
{
    int big = 256 >> lod;           /* GR_LOD_256 = 0 ... GR_LOD_1 = 8 */
    int ww = big, hh = big;
    if (big < 1) big = 1;
    /* aspect: 0 = 8x1, 1 = 4x1, 2 = 2x1, 3 = 1x1, 4 = 1x2, 5 = 1x4, 6 = 1x8 (width x height) */
    if (aspect < 3) hh = big >> (3 - aspect);
    else if (aspect > 3) ww = big >> (aspect - 3);
    if (ww < 1) ww = 1;
    if (hh < 1) hh = 1;
    *w = ww;
    *h = hh;
}

int tex_bpp(FxI32 format)
{
    return format >= GR_TEXFMT_ARGB_8332 ? 2 : 1;
}

FxU32 tex_level_bytes(int w, int h, FxI32 format)
{
    FxU32 b = (FxU32)(w * h * tex_bpp(format));
    if (b < 8) b = 8;
    return (b + 7) & ~7u;
}

FxU32 tex_mem_required(FxI32 smallLod, FxI32 largeLod, FxI32 aspect, FxI32 format)
{
    FxU32 total = 0;
    FxI32 lod;
    for (lod = largeLod; lod <= smallLod; lod++) {
        int w, h;
        tex_dims(lod, aspect, &w, &h);
        total += tex_level_bytes(w, h, format);
    }
    return total;
}

/* ------------------------------------------------------------------------- */
/* vertices                                                                  */
/* ------------------------------------------------------------------------- */
static void palettes_update(void)
{
    int t;
    for (t = 0; t < NUM_TMUS; t++)
        if (G.palette_dirty[t]) {
            G.pal_row[t] = d3d_palette_row(G.palette[t]);
            G.palette_dirty[t] = 0;
        }
}

static float g_bias;   /* current depth bias level */
static FxU32 g_stw_hint; /* GR_HINT_STWHINT flags */

/* Widescreen: a textured flat picture (w = 1 at every corner) drawn inside the main view is a 2D
 * overlay sized in screen pixels (the start countdown lights), so it goes in the 4:3 box like the HUD
 * instead of being stretched with the 3D. The horizon's haze strip is flat too but untextured, and
 * stays across the width. Set per triangle. */
static int g_flat2d;
static int g_hud;               /* this primitive is HUD, map or mirror (layers 2 to 4) */
static HudAnchor g_hud_a;

/* HUD placement. The top bar (gear and track piece, timer, position, lap) runs across the whole width:
 * the left piece keeps its size at the left edge and the extra width is shared by the timer, position
 * and lap boxes (their panels stretched, their text and pictures moved to stay centred in them); the
 * mirror box stays under the bar's right end. Pieces in the bottom left and bottom right corners go to
 * the screen's corners; anything else (messages in the middle) stays centred. HudScale shrinks or grows
 * each piece towards its anchor (the bar and the mirror box: their height and the text size). */
#define TB_SLOPE 0.97f          /* the bar's slanted dividers: x falls 0.97 for each unit down */
#define TB_MAXY  76.0f          /* the bar's lowest point (the left piece ends at y 72) */
static const float tb_b[5] = { 0.0f, 170.0f, 330.0f, 491.0f, 640.0f };   /* left piece, timer, position, lap,
                                                                          * at y 36 (dividers made upright) */
static float tb_width(void) { return hud_wide() ? FB_W / G.box_k : (float)FB_W; }   /* screen width, uniform units */
static void tb_bounds(float *B)
{
    float h = G.cfg_hud_scale, e = tb_width() - FB_W * h;   /* extra width, shared by the three boxes */
    B[0] = 0; B[1] = tb_b[1] * h; B[2] = tb_b[2] * h + e / 3; B[3] = tb_b[3] * h + e * 2 / 3; B[4] = tb_b[4] * h + e;
}
static int tb_seg(float p) { int i = 0; while (i < 3 && p >= tb_b[i + 1]) i++; return i; }
static float tb_stretch(float p)        /* upright x -> upright x on screen (uniform units) */
{
    float B[5], h = G.cfg_hud_scale; int i = tb_seg(p), j;
    tb_bounds(B);
    for (j = 1; j <= 4; j++)            /* at a divider or the end: move with it, so panels meet the dividers */
        if (fabsf(p - tb_b[j]) < 6.0f) return p * h + (B[j] - tb_b[j] * h);
    return B[i] + (p - tb_b[i]) * (B[i + 1] - B[i]) / (tb_b[i + 1] - tb_b[i]);
}
static float hud_base(float y) { return G.hud_split && y >= FB_H / 2 ? (float)(FB_H / 2) : 0.0f; }
static float hud_h(void) { return G.hud_split ? (float)(FB_H / 2) : (float)FB_H; }
static void tb_classify(HudAnchor *a, float p0, float p1)   /* p0, p1: the primitive's upright x range */
{
    float B[5], c = (p0 + p1) * 0.5f, h = G.cfg_hud_scale;
    int i0 = tb_seg(p0 + 4.0f), i1 = tb_seg(p1 - 4.0f), i = tb_seg(c);
    a->edge = 2;
    int textured = G.cb.cc[0] == GR_COMBINE_FUNCTION_SCALE_OTHER && G.cb.cc[3] == 1;   /* texture: text or picture */
    if (!textured && (i0 != i1 || p1 - p0 >= 0.5f * (tb_b[i + 1] - tb_b[i]))) { a->bar = 1; return; }   /* a panel */
    tb_bounds(B);
    a->bar = 2;                                                                 /* text, picture, divider */
    if (c - tb_b[i] < 8.0f) a->shift = B[i] - tb_b[i] * h;
    else if (tb_b[i + 1] - c < 8.0f) a->shift = B[i + 1] - tb_b[i + 1] * h;
    else a->shift = (B[i] + B[i + 1]) * 0.5f - (tb_b[i] + tb_b[i + 1]) * 0.5f * h;
}
static void tb_map(const HudAnchor *a, float *x, float *y)   /* Glide units in and out */
{
    float h = G.cfg_hud_scale, k = hud_wide() ? G.box_k : 1.0f, u, ly = *y - a->base;
    if (a->bar == 1 && *x >= FB_W - 1.0f) u = tb_width() - (FB_W - *x) * h;      /* the bar's upright right end */
    else if (a->bar == 1) u = tb_stretch(*x + (ly - 36.0f) * TB_SLOPE) - h * (ly - 36.0f) * TB_SLOPE;
    else u = *x * h + a->shift;
    *x = G.f43 && G.wide ? G.box_off + u * G.box_k : u * k;   /* 4:3 cockpit frame: the 4:3 layout, in the box */
    *y = a->base + ly * h;
}

void hud_anchor_for(float cx, float cy, HudAnchor *a)
{
    /* split screen: the same layout within each player's half (base, hh) */
    float base = hud_base(cy), hh = hud_h(), ly = cy - base;
    a->bar = 0; a->shift = 0; a->base = base;
    if (G.layer == 4) { a->ax = FB_W; a->ay = base + hh; a->edge = 1; return; }     /* map: bottom right */
    if (!G.hud_split && (G.layer == 2 || (cy < 160.0f && cy >= 40.0f && cx >= 470.0f))) {   /* the mirror box and frame */
        a->ax = FB_W; a->ay = 0; a->edge = 3; return;
    }
    if (ly < hh / 3) { a->ax = FB_W * 0.5f; a->ay = base; a->edge = 0; return; }     /* top, below the bar */
    if (ly >= hh * 0.75f) {
        if (cx < 213.0f) { a->ax = 0; a->ay = base + hh; a->edge = -1; return; }       /* bottom left */
        if (cx > 427.0f) { a->ax = FB_W; a->ay = base + hh; a->edge = 1; return; }    /* bottom right */
        a->ax = FB_W * 0.5f; a->ay = base + hh; a->edge = 0; return;                   /* bottom middle */
    }
    if (cx <= 8.0f) { a->ax = 0; a->ay = base + ly; a->edge = -1; return; }          /* edge lines (middle): the screen's edges */
    if (cx >= FB_W - 8.0f) { a->ax = FB_W; a->ay = base + ly; a->edge = 1; return; }
    a->ax = FB_W * 0.5f; a->ay = base + hh * 0.5f; a->edge = 0;                        /* middle */
}

static float hud_map_x0(const HudAnchor *a, float x)
{
    if (a->edge == 2) return (x * G.cfg_hud_scale + a->shift) * (hud_wide() ? G.box_k : 1.0f);
    if (a->edge == 3) return (tb_width() - (FB_W - x) * G.cfg_hud_scale) * (hud_wide() ? G.box_k : 1.0f);
    x = a->ax + (x - a->ax) * G.cfg_hud_scale;
    if (!hud_wide()) return x;
    if (a->edge < 0) return x * G.box_k;                       /* the screen's left edge */
    if (a->edge > 0) return FB_W - (FB_W - x) * G.box_k;       /* the screen's right edge */
    return G.box_off + x * G.box_k;                            /* centred */
}

float hud_map_x(const HudAnchor *a, float x)
{
    x = hud_map_x0(a, x);
    return G.f43 && G.wide ? G.box_off + x * G.box_k : x;     /* 4:3 cockpit frame: the 4:3 layout, in the box */
}

float hud_map_y(const HudAnchor *a, float y)
{
    return a->ay + (y - a->ay) * G.cfg_hud_scale;
}

static float unsnap(float v) { return v >= 524288.0f ? v - 786432.0f : v; }

static void hud_begin(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    float x0, x1, y0, y1, v;
    g_hud = hud_active();
    if (!g_hud) return;
    x0 = x1 = unsnap(a->x); y0 = y1 = unsnap(a->y);
    v = unsnap(b->x); if (v < x0) x0 = v; if (v > x1) x1 = v;
    v = unsnap(c->x); if (v < x0) x0 = v; if (v > x1) x1 = v;
    v = unsnap(b->y); if (v < y0) y0 = v; if (v > y1) y1 = v;
    v = unsnap(c->y); if (v < y0) y0 = v; if (v > y1) y1 = v;
    hud_anchor_for((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, &g_hud_a);
    if (G.layer == 3 && y0 >= 36.0f && y1 < 160.0f && x0 >= 470.0f) {   /* the mirror frame's edges */
        g_hud_a.ax = FB_W; g_hud_a.ay = 0; g_hud_a.edge = 3; g_hud_a.bar = 0;
    } else if (G.layer == 3 && y0 >= hud_base(y0) && y1 - hud_base(y0) <= TB_MAXY) {   /* the top bar: its upright x range */
        float p[3], p0, p1, bs = hud_base(y0) + 36.0f;
        g_hud_a.base = hud_base(y0);
        p[0] = unsnap(a->x) + (unsnap(a->y) - bs) * TB_SLOPE;
        p[1] = unsnap(b->x) + (unsnap(b->y) - bs) * TB_SLOPE;
        p[2] = unsnap(c->x) + (unsnap(c->y) - bs) * TB_SLOPE;
        p0 = fminf(p[0], fminf(p[1], p[2])); p1 = fmaxf(p[0], fmaxf(p[1], p[2]));
        tb_classify(&g_hud_a, p0, p1);
    }
}
/* A flat textured triangle (w 1) in the main view is a 2D picture drawn over the scene, such as the start
 * countdown lights, and goes in the 4:3 box. But the horizon backdrop is also drawn flat when its colours
 * make it a plain texture (Proving Grounds' storm sky), before anything else in the view: so only flat
 * triangles after the scene's first triangle in depth count. */
static int flat_overlay(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    return G.view_3d && a->oow > 0.999f && b->oow > 0.999f && c->oow > 0.999f &&
           unsnap(a->y) < 400.0f && unsnap(b->y) < 400.0f && unsnap(c->y) < 400.0f &&   /* not road right at the bottom */
           G.cb.cc[0] == GR_COMBINE_FUNCTION_SCALE_OTHER && G.cb.cc[3] == 1;   /* GR_COMBINE_OTHER_TEXTURE */
}

static void conv(const GrVertex *s, GVtx *d)
{
    float x = s->x, y = s->y;
    /* Some Glide games add 3<<18 to x/y to snap them to 1/16 pixel. */
    if (x >= 524288.0f) { x -= 786432.0f; if (!G.snap_seen) { G.snap_seen = 1; glog("vertex snapping offset detected"); } }
    if (y >= 524288.0f) y -= 786432.0f;
    if (g_hud && g_hud_a.edge == 2) tb_map(&g_hud_a, &x, &y);                    /* the top bar */
    else if (g_hud) { x = hud_map_x(&g_hud_a, x); y = hud_map_y(&g_hud_a, y); }   /* HUD, map, mirror: anchored */
    else if (ck_active()) y = G.ck_oy + y * G.ck_s;                              /* cockpit: whole width, dropped down */
    else if (G.wide && (G.layer != 1 || g_flat2d)) x = G.box_off + x * G.box_k;   /* 2D: into the centred 4:3 box */
    d->x = x; d->y = y;
    d->ooz = s->ooz;
    d->oow = s->oow;
    d->r = s->r; d->g = s->g; d->b = s->b; d->a = s->a;
    /* Glide's STW hint says which units have their own s/t and w; by default every
     * texture unit uses the vertex oow, and TMU1 uses TMU0's s/t. */
    d->s0 = s->tmuvtx[0].sow; d->t0 = s->tmuvtx[0].tow;
    d->oow0 = (g_stw_hint & 0x2) ? s->tmuvtx[0].oow : s->oow;
    if (g_stw_hint & 0x10) { d->s1 = s->tmuvtx[1].sow; d->t1 = s->tmuvtx[1].tow; }
    else { d->s1 = d->s0; d->t1 = d->t0; }
    d->oow1 = (g_stw_hint & 0x8) ? s->tmuvtx[1].oow : d->oow0;
    d->bias = g_bias;
    d->pal0 = (float)G.pal_row[0];
    d->pal1 = (float)G.pal_row[1];
    d->pad = 0;
    d->cl[0] = d->cl[1] = -1e30f; d->cl[2] = d->cl[3] = 1e30f;   /* no clamp */
}

/* HUD and other flat 2D pictures (hud_clamp). The game draws each HUD picture (gear, speed digits,
 * position, lap, record box) as a screen-aligned quad of two triangles from a larger texture. At
 * 640x480 a Voodoo samples each screen pixel close to a texel centre, so bilinear filtering barely
 * reaches past the picture's edge. Scaled up 4.5 times (2880x2160), the edge pixels blend up to half
 * a texel of whatever lies next to the picture in the texture, which showed as thin rectangle
 * outlines around each HUD picture. The game draws its HUD with w = 1 at every
 * vertex (and the W-buffer test on, LEQUAL), so a triangle with oow exactly 1.0 at all three vertices
 * is treated as a flat 2D picture and sampled only inside the s/t rectangle its vertices span. 3D
 * scenery has oow well below 1 and different at each vertex, so it is never clamped. */
static void hud_clamp(GVtx *v)
{
    float s0, s1, t0, t1, w = v[0].oow0;
    int i;
    if (!G.cfg_hud_clamp) return;
    if (w != 1.0f || v[1].oow0 != w || v[2].oow0 != w) return;
    s0 = s1 = v[0].s0 / w; t0 = t1 = v[0].t0 / w;
    for (i = 1; i < 3; i++) {
        float s = v[i].s0 / w, t = v[i].t0 / w;
        if (s < s0) s0 = s;
        if (s > s1) s1 = s;
        if (t < t0) t0 = t;
        if (t > t1) t1 = t;
    }
    for (i = 0; i < 3; i++) { v[i].cl[0] = s0; v[i].cl[1] = t0; v[i].cl[2] = s1; v[i].cl[3] = t1; }
#if NFS2_DEBUG
    {
        static int logged;
        if (!logged++) glog("HUD edge clamp: first flat 2D triangle (s %.1f..%.1f, t %.1f..%.1f)", s0, s1, t0, t1);
    }
#endif
}

/* Widescreen, asked by our glide2x.dll (Windows NT only). nfs2glide_wide_k: the factor (16.16) for the
 * game's horizontal projection scale, 0x10000 when the picture is 4:3. nfs2glide_layer: 1 while the
 * game draws its one-player main view (drawn across the whole width), 0 for everything else. */
/* nfs2glide_layer: 1 while the game draws its one-player main view (drawn across the whole width),
 * 2 its mirror view, 3 the HUD, 4 the map (placed by hud_anchor_for, sized by HudScale), 5 the cockpit
 * (our dash and its mirror, uniform across the whole width), 0 anything else. 0x101: the main view
 * behind the dropped-down cockpit. */
__declspec(dllexport) int nfs2glide_wide_k(void)
{
    return G.wide ? (int)(G.box_k * 65536.0f + 0.5f) : 0x10000;
}

/* nfs2glide_fov: the race view's angle across a 4:3 picture in degrees (FieldOfView, 70 to 110; 90 the
 * game's own). glide2x.dll scales the one-player main view's projection by tan(45) / tan(fov / 2); wider
 * screens add to the sides as before (Hor+). */
__declspec(dllexport) int nfs2glide_fov(void)
{
    return G.cfg_fov;
}

/* nfs2glide_world (Release 8), asked by glide2x.dll each view: 0 TrackDetail, 1 CarDetail (0 the game's
 * levels of detail, 1 full at every distance); 2 DrawDistance in hundredths (100 to 200); 3 MirrorDetail;
 * 4 MirrorDistance in hundredths (100 to 1000) */
__declspec(dllexport) int nfs2glide_world(int what)
{
    switch (what) {
    case 0: return G.cfg_track_detail;
    case 1: return G.cfg_car_detail;
    case 2: return G.cfg_draw_distance;
    case 3: return G.cfg_mirror_detail;
    case 4: return G.cfg_mirror_distance;
    }
    return 0;
}

/* nfs2glide_setting (Release 9): the options menu (glide2x.dll's pages) reads, sets and saves the settings
 * of nfs2glide.ini through this one export. ids and ops: src/menu_settings.h. A set is applied at once
 * (d3d_setting_applied: the picture laid out again, the pacing chosen again, the window switched on its own
 * thread); the menu decides when to save (DONE, or Keep after Apply). */
static const char *const ms_key[MS_COUNT] = {
    "Windowed", "Width", "Widescreen", "RenderHeight", "VSync", "FrameLimit", "HudScale", "MirrorBelowHud",
    "CRT", "IntegerScale", "Anisotropic", "FieldOfView", "DrawDistance", "TrackDetail", "CarDetail",
    "MirrorDetail", "MirrorDistance", "Fog", "Night", "CockpitView"
};
static const int ms_def[MS_COUNT] = { 0, 1280, 1, 0, 1, 60, 100, 1, 0, 0, 0, 90, 200, 0, 0, 0, 100, 1, 0, 0 };

static int *ms_int(int id)
{
    switch (id) {
    case MS_WINDOWED: return &G.cfg_windowed;
    case MS_WIDESCREEN: return &G.cfg_wide;
    case MS_RENDER_H: return &G.cfg_render_h;
    case MS_VSYNC: return &G.cfg_vsync;
    case MS_FRAME_LIMIT: return &G.cfg_fps_limit;
    case MS_MIRROR_DROP: return &G.cfg_mirror_drop;
    case MS_CRT: return &G.cfg_crt;
    case MS_INT_SCALE: return &G.cfg_int_scale;
    case MS_ANISO: return &G.cfg_aniso;
    case MS_FOV: return &G.cfg_fov;
    case MS_DRAW_DIST: return &G.cfg_draw_distance;
    case MS_TRACK_DETAIL: return &G.cfg_track_detail;
    case MS_CAR_DETAIL: return &G.cfg_car_detail;
    case MS_MIRROR_DETAIL: return &G.cfg_mirror_detail;
    case MS_MIRROR_DIST: return &G.cfg_mirror_distance;
    case MS_FOG: return &G.cfg_fog;
    case MS_NIGHT: return &G.cfg_night;
    case MS_COCKPIT_43: return &G.cfg_ck43;
    }
    return NULL;
}

static int ms_get(int id)
{
    int *p;
    if (id == MS_WINDOW_W) return G.cfg_width > 0 ? G.cfg_width : 1280;
    if (id == MS_HUD_SCALE) return (int)(G.cfg_hud_scale * 100.0f + 0.5f);
    p = ms_int(id);
    return p ? *p : 0;
}

/* the ini's own limits (load_config) */
static int ms_clamp(int id, int v)
{
    switch (id) {
    case MS_WINDOWED: case MS_WIDESCREEN: case MS_MIRROR_DROP: case MS_CRT: case MS_INT_SCALE:
    case MS_TRACK_DETAIL: case MS_CAR_DETAIL: case MS_MIRROR_DETAIL: case MS_FOG: case MS_NIGHT: case MS_COCKPIT_43:
        return v != 0;
    case MS_WINDOW_W: return v < FB_W ? FB_W : v > 7680 ? 7680 : v;
    case MS_RENDER_H: return v < FB_H ? 0 : v;
    case MS_VSYNC: return v < 0 || v > 2 ? 1 : v;
    case MS_FRAME_LIMIT: return v >= 64 ? 64 : 60;
    case MS_HUD_SCALE: return v < 25 ? 25 : v > 200 ? 200 : v;
    case MS_ANISO: return v < 2 ? 0 : v > 16 ? 16 : v;
    case MS_FOV: return v < 70 ? 70 : v > 110 ? 110 : v;
    case MS_DRAW_DIST: return v < 100 ? 100 : v > 200 ? 200 : v;
    case MS_MIRROR_DIST: return v < 100 ? 100 : v > 1000 ? 1000 : v;
    }
    return v;
}

static void ms_put(int id, int v)
{
    int *p;
    if (id == MS_WINDOW_W) { G.cfg_width = v; G.cfg_height = v * 3 / 4; return; }
    if (id == MS_HUD_SCALE) { G.cfg_hud_scale = (float)v / 100.0f; return; }
    p = ms_int(id);
    if (p) *p = v;
}

/* the value as the ini writes it: hundredths as "2.0", "1.25" */
static void ms_text(int id, int v, char *out, int n)
{
    if (id == MS_COCKPIT_43) { _snprintf(out, n, "%s", v ? "4:3" : "cropped"); out[n - 1] = 0; return; }
    if (id == MS_HUD_SCALE || id == MS_DRAW_DIST || id == MS_MIRROR_DIST) {
        if (v % 10) _snprintf(out, n, "%d.%02d", v / 100, v % 100);
        else _snprintf(out, n, "%d.%d", v / 100, v % 100 / 10);
    } else _snprintf(out, n, "%d", v);
    out[n - 1] = 0;
}

static int setting_locked(int id, int op, int value);
/* the menu calls this on the game's thread, outside any Glide call: under the lock, as the front-buffer
 * flush thread presents from the render targets a setting can rebuild */
__declspec(dllexport) int nfs2glide_setting(int id, int op, int value)
{
    int r;
    LOCK();
    r = setting_locked(id, op, value);
    UNLOCK();
    return r;
}
static int setting_locked(int id, int op, int value)
{
    if (op == MSO_DESKTOP_H) {
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        if (G.hwnd && GetMonitorInfoA(MonitorFromWindow(G.hwnd, MONITOR_DEFAULTTOPRIMARY), &mi))
            return mi.rcMonitor.bottom - mi.rcMonitor.top;
        return GetSystemMetrics(SM_CYSCREEN);
    }
    if (id < 0 || id >= MS_COUNT) return 0;
    switch (op) {
    case MSO_GET: return ms_get(id);
    case MSO_DEFAULT: return ms_def[id];
    case MSO_SET: {
        int old = ms_get(id), v = ms_clamp(id, value);
        if (v == old) return v;
        ms_put(id, v);
#if NFS2_DEBUG
        {   /* test aid: NFS2_MENU_REFUSE=<id> makes that setting's change fail, to see the fail back */
            char b[8];
            if (GetEnvironmentVariableA("NFS2_MENU_REFUSE", b, sizeof b) && atoi(b) == id) {
                glog("options menu: %s %d refused (NFS2_MENU_REFUSE test)", ms_key[id], v);
                ms_put(id, old);
                d3d_setting_applied(id);
                return old;
            }
        }
#endif
        if (!d3d_setting_applied(id)) {
            glog("options menu: %s %d could not be applied; back to %d", ms_key[id], v, old);
            ms_put(id, old);
            d3d_setting_applied(id);
            return old;
        }
        glog("options menu: %s %d", ms_key[id], v);
        return v;
    }
    case MSO_SAVE: {
        char ini[MAX_PATH], t[16];
        _snprintf(ini, sizeof ini, "%snfs2glide.ini", g_dir);
        ms_text(id, ms_get(id), t, sizeof t);
        if (!WritePrivateProfileStringA("glide", ms_key[id], t, ini)) { glog("options menu: could not write %s to nfs2glide.ini", ms_key[id]); return 0; }
        if (id == MS_WINDOW_W) {
            ms_text(MS_WINDOW_W, ms_get(MS_WINDOW_W) * 3 / 4, t, sizeof t);
            WritePrivateProfileStringA("glide", "Height", t, ini);
        }
        return 1;
    }
    }
    return 0;
}

/* nfs2glide_replay_night (Release 9): a saved replay's night state, kept in a side file next to it
 * (replay001.rpy -> replay001.ini, [replay] Night=0 or 1), so EA's replay file is never changed.
 * op 0: read (0 or 1; 0 when there is no side file); 1: write night (only if the replay file exists);
 * 2: delete the side file. rpy is the game's path to the replay. */
static int side_path(const char *rpy, char *out, int n)
{
    char full[MAX_PATH];
    int l;
    if (!rpy || !rpy[0] || !GetFullPathNameA(rpy, sizeof full, full, NULL)) return 0;
    l = (int)strlen(full);
    if (l < 4 || l + 1 > n || _stricmp(full + l - 4, ".rpy")) return 0;
    memcpy(out, full, l + 1);
    memcpy(out + l - 4, ".ini", 5);
    return 1;
}

__declspec(dllexport) int nfs2glide_replay_night(int op, const char *rpy, int night)
{
    char side[MAX_PATH];
    if (!side_path(rpy, side, sizeof side)) return 0;
    switch (op) {
    case 0: {
        int v = GetPrivateProfileIntA("replay", "Night", 0, side) != 0;
        glog("replay %s: %s", rpy, v ? "night (side file)" : "day");
        return v;
    }
    case 1:
        if (GetFileAttributesA(rpy) == INVALID_FILE_ATTRIBUTES) return 0;
        if (!WritePrivateProfileStringA("replay", "Night", night ? "1" : "0", side)) return 0;
        glog("replay %s saved: %s (side file)", rpy, night ? "night" : "day");
        return 1;
    case 2:
        DeleteFileA(side);
        return 1;
    }
    return 0;
}

/* nfs2glide_cockpit_oy: the cockpit drop-down's offset (16.16 Glide y units, 0 or less), so glide2x.dll
 * moves the view centre with the art: y 200 -> 200 * (1 / k) + offset */
#if NFS2_DEBUG
int g_review_shot;              /* debug: a cockpit review screenshot is due (gl_shot.c) */
/* debug, for choosing eye positions: NFS2_CKREVIEW=n steps CockpitRaise through 0, 25, 50, 75 and 100,
 * n seconds each from the first cockpit frame, with a screenshot near the end of each step */
static void ck_review(void)
{
    static int secs = -1, last = -1;
    static DWORD t0;
    DWORD ms;
    int step;
    if (secs < 0) { char b[16]; secs = GetEnvironmentVariableA("NFS2_CKREVIEW", b, sizeof b) ? atoi(b) : 0; }
    if (secs <= 0) return;
    if (!t0) t0 = GetTickCount();
    ms = GetTickCount() - t0;
    step = (int)(ms / (DWORD)(secs * 1000));
    if (step > 4) return;
    if (step != last) {
        last = step;
        G.cfg_ck_raise = step * 25;
        G.ck_oy = -(float)G.cfg_ck_raise / 100.0f * 200.0f * (G.ck_s - 1.0f);
        glog("cockpit review: CockpitRaise %d", G.cfg_ck_raise);
    }
    if (ms % (DWORD)(secs * 1000) > (DWORD)(secs * 800) && g_review_shot != step + 1 && g_review_shot >= 0) {
        static int shot_done[5];
        if (!shot_done[step]) { shot_done[step] = 1; g_review_shot = step + 1; glog("cockpit review: shot at CockpitRaise %d", step * 25); }
    }
}
#endif

__declspec(dllexport) int nfs2glide_cockpit_oy(void)
{
#if NFS2_DEBUG
    if (G.wide) ck_review();
#endif
    return G.wide ? (int)(G.ck_oy * 65536.0f) : 0;
}

/* The native-resolution cockpit mirror, for glide2x.dll's dash: nfs2glide_mirror_mask
 * gives the mirror's mask (w x h art pixels at x, y; values in gl_d3d.c) and the mirror view's left x,
 * nfs2glide_mirror_save is called before the game draws its mirror view, nfs2glide_mirror_restore at
 * HUD time. Each returns 1 when done here, 0 when glide2x.dll should use its LFB copies instead. */
__declspec(dllexport) int nfs2glide_mirror_mask(int x, int y, int w, int h, const unsigned char *m, int src_x)
{
    int r;
    LOCK();
    r = d3d_mirror_mask(x, y, w, h, m, src_x);
    UNLOCK();
    return r;
}

__declspec(dllexport) int nfs2glide_mirror_save(void)
{
    int r;
    LOCK();
    r = d3d_mirror_save();
    UNLOCK();
    return r;
}

__declspec(dllexport) int nfs2glide_mirror_restore(void)
{
    int r;
    LOCK();
    r = d3d_mirror_restore();
    UNLOCK();
    return r;
}

/* The game's 3dfx mirror box, when the cockpit view shows it, stays in front of the cockpit art: op 0 before
 * the dash is drawn (saves the box's picture, 1 if there was one this frame), op 1 after it (puts it back). */
__declspec(dllexport) int nfs2glide_box_keep(int op)
{
    int r;
    LOCK();
    r = d3d_box_keep(op);
    UNLOCK();
    return r;
}

/* nfs2glide_cockpit_clear_y: on a wide screen (MirrorBelowHud=1, the default), the first cockpit art row (16.16)
 * clear of the top bar (its bottom edge at about 38 of 480, scaled by HudScale, plus 2), so glide2x.dll
 * can lower the cockpit mirror to it; 0 otherwise (the mirror stays where the art has it). */
__declspec(dllexport) int nfs2glide_cockpit_clear_y(void)
{
    float y;
    if (!G.wide || !G.cfg_mirror_drop || G.ck_s <= 0) return 0;
    y = (40.0f * G.cfg_hud_scale - G.ck_oy) / G.ck_s;
    return y > 0 ? (int)(y * 65536.0f) : 0;
}

/* nfs2glide_cockpit_43: CockpitView=4:3 on a wide picture. glide2x.dll calls it with 1 when the one-player
 * main view about to be drawn is the cockpit view, 0 when it is another view: 1 back means the frame is
 * drawn 4:3 (the game's 4:3 projection, everything in the centred 4:3 box with side bars, the HUD as on a
 * 4:3 screen). -1 only asks whether the 4:3 cockpit is on. */
__declspec(dllexport) int nfs2glide_cockpit_43(int on)
{
    int f = G.wide && G.cfg_ck43;
    if (on < 0) return f;
    f = f && on;
    LOCK();
    if (f != G.f43) {
        d3d_flush(); G.f43 = f; G.dirty = 1;
#if NFS2_DEBUG
        glog("cockpit view: %s", f ? "4:3 (CockpitView=4:3)" : "wide");
#endif
    }
    UNLOCK();
    return f;
}

/* nfs2glide_sprite: glide2x.dll draws one of the game's screen quads (rain, snow, drops on the screen,
 * sized in screen pixels) between 1 and 0: kept at their 4:3 shape on a wide picture. No flush needed. */
__declspec(dllexport) void nfs2glide_sprite(int on)
{
    G.sprite = on != 0;
}

__declspec(dllexport) void nfs2glide_layer(int layer)
{
    LOCK();
    int ck = (layer & 0x100) != 0;      /* with layer 1: the cockpit drop-down is on */
    int split = (layer & 0x200) != 0;   /* with the HUD layers: split screen, placed per player's half */
    layer &= 0xff;
    if (layer < 0 || layer > 5) layer = 0;
    if (layer != G.layer || ck != G.ck_main || split != G.hud_split) {
        d3d_flush(); G.layer = layer; G.ck_main = ck; G.hud_split = split; G.dirty = 1;
    }
    if (ck) G.ck_frame = 1;
    if (layer == 1) G.view_3d = 0;      /* a main view begins: nothing in depth drawn in it yet */
#if NFS2_DEBUG
    {
        static int logged;
        if (layer == 1 && !logged++) glog("widescreen: first main view drawn (%s); HUD scale %.2f", G.wide ? "across the whole width" : "4:3", G.cfg_hud_scale);
    }
#endif
    UNLOCK();
}

static int culled(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    float dxAB, dxBC, dyAB, dyBC, area;
    int mode = G.cull_mode;
    if (mode == GR_CULL_DISABLE) return 0;
    if (G.cfg_cull_invert) mode = (mode == GR_CULL_NEGATIVE) ? GR_CULL_POSITIVE : GR_CULL_NEGATIVE;
    dxAB = a->x - b->x; dxBC = b->x - c->x;
    dyAB = a->y - b->y; dyBC = b->y - c->y;
    area = dxAB * dyBC - dxBC * dyAB;
    /* as in Glide: NEGATIVE culls area < 0, POSITIVE culls area >= 0 */
    if (mode == GR_CULL_NEGATIVE) return area < 0.0f;
    return area >= 0.0f;
}

/* Rain streaks: the game draws each as a small additive quad from its top point, two pixels wide at the
 * bottom, sized in screen pixels; stretched across a wide picture they became long slanted dashes
 * (jayyanz, Proving Grounds at 32:9). The raindrops that land on the screen and the snowflakes are the
 * same kind of picture. glide2x.dll tells us when it draws one (nfs2glide_sprite, all the game's weather
 * pictures, render list type 6); those keep their 4:3 shape around their first corner, which itself is
 * placed across the width like the rest of the scene.
 * Release 8: the older guess (an additive triangle whose first two points are the same, the triangles
 * after it from that point, or one right at the eye) is gone. The game's own clipper makes such triangles
 * out of far additive polygons cut at the screen edge, and the triangles fanned from the cut corner were
 * squeezed towards it: a piece of the sky haze in the wrong place for a frame (North Country at 32:9,
 * jayyanz; Glide recording 5 Dec 2026, 6 frames in 843). */
static int streak(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    (void)a; (void)b; (void)c;
    return G.sprite && G.layer == 1 && G.wide;   /* the game's screen quads (weather), told by glide2x.dll */
}

static void unstretch(GrVertex *p, float ax)
{
    float x = unsnap(p->x), x0 = unsnap(ax);
    p->x += (x - x0) * (G.box_k - 1.0f);
}

static void tri(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    GVtx v[3];
    GrVertex sa, sb, sc;
    if (culled(a, b, c)) return;
    palettes_update();
#if NFS2_DEBUG
    if (G.layer == 1 && G.wide && G.view_3d && ((G.blend_rgb_sf == 1 && G.blend_rgb_df == 4) || G.sprite)) {
        /* additive pictures in the main view: streaks (rain) kept at their shape, and any other small one
         * listed (snow or sparks drawn some other way would show up here) */
        static int nstreak, nother;
        float x0 = fminf(unsnap(a->x), fminf(unsnap(b->x), unsnap(c->x))), x1 = fmaxf(unsnap(a->x), fmaxf(unsnap(b->x), unsnap(c->x)));
        float y0 = fminf(unsnap(a->y), fminf(unsnap(b->y), unsnap(c->y))), y1 = fmaxf(unsnap(a->y), fmaxf(unsnap(b->y), unsnap(c->y)));
        int is = G.sprite;
        if (is && !nstreak++) glog("widescreen: screen quads (rain, snow, screen drops) seen, kept at their 4:3 shape (first at %.0f,%.0f)", x0, y0);
        else if (!is && x1 - x0 < 32 && y1 - y0 < 32 && nother < 12) {
            nother++;
            glog("widescreen: other small additive triangle in the main view: %.1f,%.1f %.1f,%.1f %.1f,%.1f oow %.4f alpha %.0f",
                 unsnap(a->x), unsnap(a->y), unsnap(b->x), unsnap(b->y), unsnap(c->x), unsnap(c->y), a->oow, a->a);
        }
    }
#endif
    if (streak(a, b, c)) {
        sa = *a; sb = *b; sc = *c;
        unstretch(&sb, a->x); unstretch(&sc, a->x);
        a = &sa; b = &sb; c = &sc;
    }
    g_flat2d = G.layer == 1 && G.wide && flat_overlay(a, b, c);
    if (G.layer == 1 && (a->oow <= 0.999f || b->oow <= 0.999f || c->oow <= 0.999f)) G.view_3d = 1;
    hud_begin(a, b, c);
#if NFS2_DEBUG
    if (g_flat2d) {   /* which overlays are moved into the box (countdown lights; anything else shows up here) */
        static float seen[16][4];
        static int nseen;
        float x0 = a->x, x1 = a->x, y0 = a->y, y1 = a->y;
        int i;
        x0 = fminf(x0, fminf(b->x, c->x)); x1 = fmaxf(x1, fmaxf(b->x, c->x));
        y0 = fminf(y0, fminf(b->y, c->y)); y1 = fmaxf(y1, fmaxf(b->y, c->y));
        for (i = 0; i < nseen; i++)
            if (fabsf(seen[i][0] - x0) < 2 && fabsf(seen[i][1] - y0) < 2 && fabsf(seen[i][2] - x1) < 2 && fabsf(seen[i][3] - y1) < 2) break;
        if (i == nseen && nseen < 16) {
            seen[nseen][0] = x0; seen[nseen][1] = y0; seen[nseen][2] = x1; seen[nseen][3] = y1; nseen++;
            if (x0 >= 524288.0f) { x0 -= 786432.0f; x1 -= 786432.0f; }
            if (y0 >= 524288.0f) { y0 -= 786432.0f; y1 -= 786432.0f; }
            glog("widescreen: 2D overlay in the main view drawn in the 4:3 box: x %.0f..%.0f, y %.0f..%.0f", x0, x1, y0, y1);
        }
    }
#endif
    if (G.layer == 1) G.frame_wide = 1;
    conv(a, &v[0]); conv(b, &v[1]); conv(c, &v[2]);
    g_flat2d = 0;
    g_hud = 0;
    hud_clamp(v);
    d3d_add_tris(v, 3);
}

/* lines and points as quads one Glide pixel wide */
static void quad_from(const GrVertex *a, const GrVertex *b, float ox, float oy)
{
    GrVertex p[4];
    p[0] = *a; p[1] = *b; p[2] = *b; p[3] = *a;
    p[0].x -= ox; p[0].y -= oy; p[1].x -= ox; p[1].y -= oy;
    p[2].x += ox; p[2].y += oy; p[3].x += ox; p[3].y += oy;
    {
        GVtx v[6];
        palettes_update();
        hud_begin(a, b, b);
        conv(&p[0], &v[0]); conv(&p[1], &v[1]); conv(&p[2], &v[2]);
        conv(&p[0], &v[3]); conv(&p[2], &v[4]); conv(&p[3], &v[5]);
        g_hud = 0;
        d3d_add_tris(v, 6);
    }
}

/* A Glide line fills one pixel row (x-major) or column (y-major): the pixel whose centre is nearest the
 * line, row floor(v - 0.5) for coordinate v. Drawn as a quad over exactly that scaled pixel, so at a high
 * render size it still meets what the game drew next to it (the top bar's outline under its panels showed
 * a thin strip of background when the quad was centred on v, half a pixel off). */
static float line_shift(float v)
{
    float u = v >= 524288.0f ? v - 786432.0f : v;
    return floorf(u - 0.5f) + 0.5f - u;            /* moves v to that pixel's centre */
}

static void line(const GrVertex *a, const GrVertex *b)
{
    float dx = b->x - a->x, dy = b->y - a->y;
    GrVertex a2 = *a, b2 = *b;
    if (fabsf(dx) >= fabsf(dy)) {                   /* x-major: one pixel row, widened in y */
        a2.y += line_shift(a->y); b2.y += line_shift(b->y);
        quad_from(&a2, &b2, 0.0f, 0.5f);
    } else {                                        /* y-major: one pixel column, widened in x */
        a2.x += line_shift(a->x); b2.x += line_shift(b->x);
        quad_from(&a2, &b2, 0.5f, 0.0f);
    }
}

/* ------------------------------------------------------------------------- */
/* init / board / window                                                     */
/* ------------------------------------------------------------------------- */
static void set_defaults(void)
{
    int t;
    G.render_buffer = GR_BUFFER_BACKBUFFER;
    G.cull_mode = GR_CULL_DISABLE;
    G.depth_mode = GR_DEPTHBUFFER_DISABLE;
    G.depth_func = 1;               /* GR_CMP_LESS */
    G.depth_mask = 0;
    G.blend_rgb_sf = 4; G.blend_rgb_df = 0; G.blend_a_sf = 4; G.blend_a_df = 0;   /* ONE, ZERO */
    G.color_mask_rgb = 1; G.color_mask_a = 1;
    G.clip[0] = 0; G.clip[1] = 0; G.clip[2] = FB_W; G.clip[3] = FB_H;
    G.const_color = 0xFFFFFFFF;
    memset(&G.cb, 0, sizeof G.cb);
    G.cb.vp[0] = 2.0f / FB_W; G.cb.vp[1] = -2.0f / FB_H;
    G.cb.cc[0] = GR_COMBINE_FUNCTION_LOCAL;   /* iterated colour */
    G.cb.ac[0] = GR_COMBINE_FUNCTION_LOCAL;
    G.cb.t0c[0] = GR_COMBINE_FUNCTION_LOCAL; G.cb.t0c[2] = GR_COMBINE_FUNCTION_LOCAL;
    G.cb.t1c[0] = GR_COMBINE_FUNCTION_LOCAL; G.cb.t1c[2] = GR_COMBINE_FUNCTION_LOCAL;
    G.cb.constColor[0] = G.cb.constColor[1] = G.cb.constColor[2] = G.cb.constColor[3] = 1.0f;
    G.cb.at[0] = GR_CMP_ALWAYS;
    for (t = 0; t < NUM_TMUS; t++) {
        G.tex_filter_min[t] = G.tex_filter_mag[t] = 1;
        G.tex_clamp_s[t] = G.tex_clamp_t[t] = 0;
        G.tex_mipmode[t] = 0;
        G.tex_lodbias[t] = 0;
        G.bound[t] = NULL;
        G.palette_dirty[t] = 1;
    }
    G.dirty = 1;
}

void GAPI grGlideInit(void)
{
    int t;
    LOCK();
    glog("grGlideInit");
    for (t = 0; t < NUM_TMUS; t++)
        if (!G.tmu_mem[t]) G.tmu_mem[t] = (uint8_t *)VirtualAlloc(NULL, TMU_MEM_SIZE, MEM_COMMIT, PAGE_READWRITE);
    if (!G.shadow[0]) {
        G.shadow[0] = (uint16_t *)VirtualAlloc(NULL, FB_W * FB_H * 2, MEM_COMMIT, PAGE_READWRITE);
        G.shadow[1] = (uint16_t *)VirtualAlloc(NULL, FB_W * FB_H * 2, MEM_COMMIT, PAGE_READWRITE);
        G.lock_conv = VirtualAlloc(NULL, FB_W * FB_H * 4, MEM_COMMIT, PAGE_READWRITE);
    }
    set_defaults();
    UNLOCK();
}

void GAPI grGlideShutdown(void)
{
    LOCK();
    glog("grGlideShutdown");
    win_detach();
    d3d_close();
    G.open = 0;
    UNLOCK();
}

void GAPI grGlideGetVersion(char *version)
{
    /* the game's detect code scores versions "2.3".."2.42" highest */
    if (version) strcpy(version, "2.42");
}

/*
 * The game's GrHwConfiguration is smaller than the Glide 2.43 SDK one (its
 * headers had fewer TMUs per board), and its renderer function pointers
 * (0x640054, 0x640058 = draw triangle) sit right behind its copy at 0x63FFBC.
 * Clearing the full SDK-sized struct wiped them and the first 3D frame called
 * address 0. So write only num_sst and board 0: type plus a 2-TMU Voodoo
 * config, 40 bytes in all, which fits every Glide 2.x layout.
 */
typedef struct {
    FxI32 num_sst;
    FxI32 type;
    FxI32 fbRam, fbiRev, nTexelfx;
    FxBool sliDetect;
    GrTMUConfig_t tmu[2];
} HwConfigMin;

FxBool GAPI grSstQueryBoards(GrHwConfiguration *hw)
{
    if (hw) hw->num_sst = 1;
    return 1;
}

FxBool GAPI grSstQueryHardware(GrHwConfiguration *hw)
{
    HwConfigMin c;
    if (!hw) return 0;
    memset(&c, 0, sizeof c);
    c.num_sst = 1;
    c.type = 0;            /* GR_SSTTYPE_VOODOO (the game only checks for type 1, Voodoo Rush) */
    c.fbRam = 4;
    c.fbiRev = 2;
    c.nTexelfx = 2;
    c.tmu[0].tmuRev = 1; c.tmu[0].tmuRam = 4;
    c.tmu[1].tmuRev = 1; c.tmu[1].tmuRam = 4;
    memcpy(hw, &c, sizeof c);
    return 1;
}

void GAPI grSstSelect(int which) { (void)which; }

/* NFS II SE passes no window (hwnd 0): Glide 2 on a Voodoo takes over the screen by itself.
 * Use the game's own window: the active one if it belongs to this process, else the first
 * visible top-level window of this process, else any of its windows, else one of our own. */
static BOOL CALLBACK find_wnd(HWND h, LPARAM lp)
{
    HWND *best = (HWND *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    if (IsWindowVisible(h)) { best[0] = h; return FALSE; }
    if (!best[1]) best[1] = h;
    return TRUE;
}

static LRESULT CALLBACK own_wndproc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }

static HWND game_window(FxU32 hwnd)
{
    HWND h = (HWND)(uintptr_t)hwnd, best[2] = { NULL, NULL };
    DWORD pid = 0;
    if (h && IsWindow(h)) return h;
    h = GetActiveWindow();
    if (!h) h = GetForegroundWindow();
    if (h) { GetWindowThreadProcessId(h, &pid); if (pid == GetCurrentProcessId()) return h; }
    EnumWindows(find_wnd, (LPARAM)best);
    if (best[0] || best[1]) return best[0] ? best[0] : best[1];
    {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = own_wndproc; wc.hInstance = g_self; wc.lpszClassName = "nfs2glide";
        wc.hCursor = NULL;
        if (!RegisterClassA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            glog("RegisterClass failed (%lu)", GetLastError());
        h = CreateWindowExA(0, "nfs2glide", "Need for Speed II SE", WS_POPUP | WS_VISIBLE, 0, 0, FB_W, FB_H,
                            NULL, NULL, g_self, NULL);
        glog("no game window found: created our own (0x%08lx, error %lu)", (unsigned long)(uintptr_t)h, h ? 0 : GetLastError());
        return h;
    }
}

FxBool GAPI grSstWinOpen(FxU32 hwnd, FxI32 res, FxI32 refresh, FxI32 cformat, FxI32 origin, int ncol, int naux)
{
    HWND wnd;
    FxBool ok;
    LOCK();
    glog("grSstWinOpen(hwnd 0x%08lx, res %ld, refresh %ld, colour format %ld, origin %ld, %d colour, %d aux)",
         (unsigned long)hwnd, (long)res, (long)refresh, (long)cformat, (long)origin, ncol, naux);
    if (res != 7) glog("note: resolution %ld requested; this build always uses a 640x480 Glide screen", (long)res);
    if (origin != GR_ORIGIN_UPPER_LEFT) glog("note: lower-left origin requested; not supported yet");
    if (G.open) d3d_close();
    wnd = game_window(hwnd);
    if (wnd != (HWND)(uintptr_t)hwnd) {
        char cls[64] = "";
        GetClassNameA(wnd, cls, sizeof cls);
        glog("window used: 0x%08lx, class \"%s\"", (unsigned long)(uintptr_t)wnd, cls);
    }
    ok = d3d_open(wnd);
    G.open = ok;
    if (ok) {
        win_attach(G.hwnd);
        memset(G.shadow[0], 0, FB_W * FB_H * 2);
        memset(G.shadow[1], 0, FB_W * FB_H * 2);
        G.gpu_newer[0] = G.gpu_newer[1] = 0;
    }
    G.dirty = 1;
    UNLOCK();
    return ok;
}

void GAPI grSstWinClose(void)
{
    LOCK();
    glog("grSstWinClose");
    win_detach();
    d3d_close();
    G.open = 0;
    UNLOCK();
}

void GAPI grSstIdle(void) { LOCK(); d3d_flush(); d3d_present_front_if_needed(1); UNLOCK(); }
FxBool GAPI grSstIsBusy(void) { return 0; }
FxU32 GAPI grSstStatus(void) { return 0x0FFFF03F; }   /* idle, no swaps pending */
FxU32 GAPI grSstScreenWidth(void) { return FB_W; }
FxU32 GAPI grSstScreenHeight(void) { return FB_H; }
FxBool GAPI grSstVRetraceOn(void) { return 1; }
FxU32 GAPI grSstVideoLine(void) { return 0; }
void GAPI grSstOrigin(FxI32 origin) { if (origin != GR_ORIGIN_UPPER_LEFT) glog("grSstOrigin(%ld) not supported", (long)origin); }
FxBool GAPI grSstControl(FxU32 code) { (void)code; return 1; }
int GAPI grBufferNumPending(void) { return 0; }
void GAPI grHints(FxU32 type, FxU32 flags)
{
    if (type == 0) {   /* GR_HINT_STWHINT */
        LOCK();
        g_stw_hint = flags;
        glog("grHints(STWHINT, 0x%lx)", (unsigned long)flags);
        UNLOCK();
    }
}
void GAPI grDitherMode(FxI32 mode) { (void)mode; }
void GAPI grSplash(float x, float y, float w, float h, FxU32 frame) { (void)x; (void)y; (void)w; (void)h; (void)frame; }
void GAPI grGlideShamelessPlug(FxBool on) { (void)on; }

/* ------------------------------------------------------------------------- */
/* buffers                                                                   */
/* ------------------------------------------------------------------------- */
void GAPI grBufferClear(FxU32 color, FxU32 alpha, FxU32 depth)
{
    LOCK();
    FSI(g_fs.clears++);
    if (G.open) d3d_clear(color, alpha, depth);
    UNLOCK();
}

#if NFS2_DEBUG
/* Debug: frame timing once a minute, so smoothness and game speed can be checked from the log
 * (for testing). Time between the game's buffer swaps; loading screens show as long
 * frames, so the count over 100 ms is mostly loading. */
struct fstat_t g_fs;
static void frame_stats(void)
{
    static double minute_start, last, longest;
    static unsigned frames, over34, over100;
    double now = gnow_ms();
    if (last > 0) {
        double dt = now - last;
        if (dt > longest) longest = dt;
        if (dt > 34.0) over34++;
        if (dt > 100.0) over100++;
    } else minute_start = now;
    last = now;
    frames++;
    {   /* NFS2_STATS_SECS=<n>: every n seconds instead of every minute */
        static double every;
        if (every == 0) { char b[16]; every = GetEnvironmentVariableA("NFS2_STATS_SECS", b, sizeof b) && atoi(b) > 0 ? atoi(b) * 1000.0 : 60000.0; }
        if (now - minute_start >= every) {
            double secs = (now - minute_start) / 1000.0;
            glog("last %s: %u frames (%.1f a second), longest %.0f ms, %u over 34 ms, %u over 100 ms",
                 every == 60000.0 ? "minute" : "interval", frames, frames / secs, longest, over34, over100);
            glog("  a frame: LFB locks front %.1f back %.1f, write unlocks front %.1f back %.1f (%.2f ms), region reads %.1f writes %.1f, "
                 "GPU read-backs %.2f (%.2f ms), texture loads %.1f, triangles %.0f, clears %.1f, swap %.2f ms",
                 g_fs.lfb_lock[0] / (double)frames, g_fs.lfb_lock[1] / (double)frames, g_fs.lfb_unlock_w[0] / (double)frames,
                 g_fs.lfb_unlock_w[1] / (double)frames, g_fs.unlock_ms / frames, g_fs.read_region / (double)frames,
                 g_fs.write_region / (double)frames, g_fs.readback / (double)frames, g_fs.readback_ms / frames,
                 g_fs.tex_dl / (double)frames, g_fs.tris / (double)frames, g_fs.clears / (double)frames, g_fs.swap_ms / frames);
            memset(&g_fs, 0, sizeof g_fs);
            minute_start = now; frames = over34 = over100 = 0; longest = 0;
        }
    }
}
#endif

void GAPI grBufferSwap(int interval)
{
    LOCK();
#if NFS2_DEBUG
    g_watch_swap_tid = (LONG)GetCurrentThreadId();
    watch_start();
    frame_stats();
#endif
#if NFS2_DEBUG
    { double t0 = gnow_ms(); if (G.open) d3d_swap(interval); g_fs.swap_ms += gnow_ms() - t0; }
#else
    if (G.open) d3d_swap(interval);
#endif
    UNLOCK();
}

void GAPI grRenderBuffer(FxI32 buffer)
{
    LOCK();
    if (buffer != G.render_buffer) {
        d3d_flush();
        G.render_buffer = buffer == GR_BUFFER_FRONTBUFFER ? 0 : 1;
        G.dirty = 1;
    }
    UNLOCK();
}

/* ------------------------------------------------------------------------- */
/* drawing                                                                   */
/* ------------------------------------------------------------------------- */
void GAPI grDrawTriangle(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    LOCK();
    FSI(g_fs.tris++);
    if (G.open) tri(a, b, c);
    UNLOCK();
}

void GAPI grAADrawTriangle(const GrVertex *a, const GrVertex *b, const GrVertex *c,
                           FxBool ab, FxBool bc, FxBool ca)
{
    (void)ab; (void)bc; (void)ca;
    LOCK();
    if (G.open) tri(a, b, c);
    UNLOCK();
}

void GAPI guDrawTriangleWithClip(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    LOCK();
    if (G.open) tri(a, b, c);
    UNLOCK();
}

void GAPI guAADrawTriangleWithClip(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    LOCK();
    if (G.open) tri(a, b, c);
    UNLOCK();
}

void GAPI guMPDrawTriangle(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    LOCK();
    if (G.open) tri(a, b, c);
    UNLOCK();
}

void GAPI grDrawLine(const GrVertex *a, const GrVertex *b)
{
    LOCK();
    if (G.open) line(a, b);
    UNLOCK();
}

void GAPI grAADrawLine(const GrVertex *a, const GrVertex *b)
{
    LOCK();
    if (G.open) line(a, b);
    UNLOCK();
}

void GAPI grDrawPoint(const GrVertex *p)
{
    GrVertex q = *p;
    LOCK();
    q.x += 0.5f;
    if (G.open) { GrVertex a = *p; a.x -= 0.5f; quad_from(&a, &q, 0.0f, 0.5f); }
    UNLOCK();
}

void GAPI grAADrawPoint(const GrVertex *p) { grDrawPoint(p); }

static void fan(int n, const int *ilist, const GrVertex *verts)
{
    int i;
    for (i = 1; i + 1 < n; i++) {
        const GrVertex *a = &verts[ilist ? ilist[0] : 0];
        const GrVertex *b = &verts[ilist ? ilist[i] : i];
        const GrVertex *c = &verts[ilist ? ilist[i + 1] : i + 1];
        tri(a, b, c);
    }
}

void GAPI grDrawPolygon(int n, const int *ilist, const GrVertex *v) { LOCK(); if (G.open) fan(n, ilist, v); UNLOCK(); }
void GAPI grDrawPlanarPolygon(int n, const int *ilist, const GrVertex *v) { LOCK(); if (G.open) fan(n, ilist, v); UNLOCK(); }
void GAPI grAADrawPolygon(int n, const int *ilist, const GrVertex *v) { LOCK(); if (G.open) fan(n, ilist, v); UNLOCK(); }
void GAPI grDrawPolygonVertexList(int n, const GrVertex *v) { LOCK(); if (G.open) fan(n, NULL, v); UNLOCK(); }
void GAPI grDrawPlanarPolygonVertexList(int n, const GrVertex *v) { LOCK(); if (G.open) fan(n, NULL, v); UNLOCK(); }
void GAPI grAADrawPolygonVertexList(int n, const GrVertex *v) { LOCK(); if (G.open) fan(n, NULL, v); UNLOCK(); }
void GAPI guDrawPolygonVertexListWithClip(int n, const GrVertex *v) { LOCK(); if (G.open) fan(n, NULL, v); UNLOCK(); }

/* ------------------------------------------------------------------------- */
/* render state                                                              */
/* ------------------------------------------------------------------------- */
#define SET4(arr, a0, a1, a2, a3) do { \
    if ((arr)[0] != (uint32_t)(a0) || (arr)[1] != (uint32_t)(a1) || (arr)[2] != (uint32_t)(a2) || (arr)[3] != (uint32_t)(a3)) { \
        d3d_flush(); (arr)[0] = (a0); (arr)[1] = (a1); (arr)[2] = (a2); (arr)[3] = (a3); G.dirty = 1; } } while (0)

void GAPI grColorCombine(FxI32 func, FxI32 factor, FxI32 local, FxI32 other, FxBool invert)
{
    LOCK();
    SET4(G.cb.cc, func, factor, local, other);
    if (G.cb.inv[0] != (uint32_t)(invert != 0)) { d3d_flush(); G.cb.inv[0] = invert != 0; G.dirty = 1; }
    UNLOCK();
}

void GAPI grAlphaCombine(FxI32 func, FxI32 factor, FxI32 local, FxI32 other, FxBool invert)
{
    LOCK();
    SET4(G.cb.ac, func, factor, local, other);
    if (G.cb.inv[1] != (uint32_t)(invert != 0)) { d3d_flush(); G.cb.inv[1] = invert != 0; G.dirty = 1; }
    UNLOCK();
}

void GAPI grTexCombine(FxI32 tmu, FxI32 rgb_func, FxI32 rgb_factor, FxI32 a_func, FxI32 a_factor,
                       FxBool rgb_inv, FxBool a_inv)
{
    LOCK();
    if (tmu == 0) {
        SET4(G.cb.t0c, rgb_func, rgb_factor, a_func, a_factor);
        if (G.cb.tinv[0] != (uint32_t)(rgb_inv != 0) || G.cb.tinv[1] != (uint32_t)(a_inv != 0)) {
            d3d_flush(); G.cb.tinv[0] = rgb_inv != 0; G.cb.tinv[1] = a_inv != 0; G.dirty = 1;
        }
    } else if (tmu == 1) {
        SET4(G.cb.t1c, rgb_func, rgb_factor, a_func, a_factor);
        if (G.cb.tinv[2] != (uint32_t)(rgb_inv != 0) || G.cb.tinv[3] != (uint32_t)(a_inv != 0)) {
            d3d_flush(); G.cb.tinv[2] = rgb_inv != 0; G.cb.tinv[3] = a_inv != 0; G.dirty = 1;
        }
    }
    UNLOCK();
}

/* old-style texture combine presets (GR_TEXTURECOMBINE_*) */
void GAPI grTexCombineFunction(FxI32 tmu, FxI32 fnc)
{
    switch (fnc) {
    case 0: grTexCombine(tmu, 0, 0, 0, 0, 0, 0); break;                       /* ZERO */
    case 1: grTexCombine(tmu, 1, 0, 1, 0, 0, 0); break;                       /* DECAL */
    case 2: grTexCombine(tmu, 3, 8, 3, 8, 0, 0); break;                       /* OTHER */
    case 3: grTexCombine(tmu, 4, 8, 4, 8, 0, 0); break;                       /* ADD */
    case 4: grTexCombine(tmu, 3, 1, 3, 1, 0, 0); break;                       /* MULTIPLY */
    case 5: grTexCombine(tmu, 6, 8, 6, 8, 0, 0); break;                       /* SUBTRACT */
    case 6: grTexCombine(tmu, 7, 4, 7, 4, 0, 0); break;                       /* DETAIL */
    case 7: grTexCombine(tmu, 7, 4, 7, 4, 0, 0); break;                       /* DETAIL_OTHER */
    case 8: grTexCombine(tmu, 7, 5, 7, 5, 0, 0); break;                       /* TRILINEAR_ODD */
    case 9: grTexCombine(tmu, 7, 0xd, 7, 0xd, 0, 0); break;                   /* TRILINEAR_EVEN */
    case 10: grTexCombine(tmu, 1, 0, 1, 0, 1, 1); break;                      /* ONE */
    default: grTexCombine(tmu, 1, 0, 1, 0, 0, 0); break;
    }
}
void GAPI guTexCombineFunction(FxI32 tmu, FxI32 fnc) { grTexCombineFunction(tmu, fnc); }

void GAPI grConstantColorValue(FxU32 c)
{
    LOCK();
    if (c != G.const_color) {
        d3d_flush();
        G.const_color = c;
        /* Glide 2 default colour format is ARGB */
        G.cb.constColor[0] = ((c >> 16) & 255) / 255.0f;
        G.cb.constColor[1] = ((c >> 8) & 255) / 255.0f;
        G.cb.constColor[2] = (c & 255) / 255.0f;
        G.cb.constColor[3] = ((c >> 24) & 255) / 255.0f;
        G.dirty = 1;
    }
    UNLOCK();
}

void GAPI grConstantColorValue4(float a, float r, float g, float b)
{
    LOCK();
    d3d_flush();
    G.cb.constColor[0] = r / 255.0f; G.cb.constColor[1] = g / 255.0f;
    G.cb.constColor[2] = b / 255.0f; G.cb.constColor[3] = a / 255.0f;
    G.dirty = 1;
    UNLOCK();
}

void GAPI grAlphaBlendFunction(FxI32 rgb_sf, FxI32 rgb_df, FxI32 a_sf, FxI32 a_df)
{
    LOCK();
    if (rgb_sf != G.blend_rgb_sf || rgb_df != G.blend_rgb_df || a_sf != G.blend_a_sf || a_df != G.blend_a_df) {
        d3d_flush();
        G.blend_rgb_sf = rgb_sf; G.blend_rgb_df = rgb_df; G.blend_a_sf = a_sf; G.blend_a_df = a_df;
        G.dirty = 1;
    }
    UNLOCK();
}

void GAPI grAlphaTestFunction(FxI32 f)
{
    LOCK();
    if (G.cb.at[0] != (uint32_t)f) { d3d_flush(); G.cb.at[0] = f; G.dirty = 1; }
    UNLOCK();
}

void GAPI grAlphaTestReferenceValue(FxU8 v)
{
    LOCK();
    if (G.cb.at[1] != v) { d3d_flush(); G.cb.at[1] = v; G.dirty = 1; }
    UNLOCK();
}

void GAPI grChromakeyMode(FxI32 mode)
{
    LOCK();
    if (G.cb.at[2] != (uint32_t)(mode != 0)) { d3d_flush(); G.cb.at[2] = mode != 0; G.dirty = 1; }
    UNLOCK();
}

void GAPI grChromakeyValue(FxU32 v)
{
    LOCK();
    if (G.cb.at[3] != (v & 0xFFFFFF)) { d3d_flush(); G.cb.at[3] = v & 0xFFFFFF; G.dirty = 1; }
    UNLOCK();
}

void GAPI grCullMode(FxI32 mode) { G.cull_mode = mode; }   /* culling is done on the CPU */

void GAPI grDepthBufferMode(FxI32 mode)
{
    LOCK();
    if (mode != G.depth_mode) { d3d_flush(); G.depth_mode = mode; G.cb.inv[2] = mode; G.dirty = 1; }
    UNLOCK();
}

void GAPI grDepthBufferFunction(FxI32 f)
{
    LOCK();
    if (f != G.depth_func) { d3d_flush(); G.depth_func = f; G.dirty = 1; }
    UNLOCK();
}

void GAPI grDepthMask(FxBool on)
{
    LOCK();
    if ((on != 0) != G.depth_mask) { d3d_flush(); G.depth_mask = on != 0; G.dirty = 1; }
    UNLOCK();
}

/* per-vertex, so changing it never breaks a batch */
void GAPI grDepthBiasLevel(FxI32 level) { g_bias = (float)(int16_t)level; }

void GAPI grColorMask(FxBool rgb, FxBool a)
{
    LOCK();
    if ((rgb != 0) != G.color_mask_rgb || (a != 0) != G.color_mask_a) {
        d3d_flush(); G.color_mask_rgb = rgb != 0; G.color_mask_a = a != 0; G.dirty = 1;
    }
    UNLOCK();
}

void GAPI grClipWindow(FxU32 minx, FxU32 miny, FxU32 maxx, FxU32 maxy)
{
    LOCK();
    if ((int)minx != G.clip[0] || (int)miny != G.clip[1] || (int)maxx != G.clip[2] || (int)maxy != G.clip[3]) {
        d3d_flush();
        G.clip[0] = minx; G.clip[1] = miny; G.clip[2] = maxx; G.clip[3] = maxy;
        G.dirty = 1;
    }
    UNLOCK();
}

/* Fog. The game sets table fog per track at every race start and changes the table and colour
 * with the player's position on the track. Mode 2
 * (GR_FOG_WITH_TABLE) is drawn in the shader; the other modes are not used by this game. */
void GAPI grFogMode(FxI32 mode)
{
    uint32_t m;
    LOCK();
    G.fog_mode_game = (uint32_t)mode;      /* kept, so a Fog change during a race (debug key) applies at once */
    m = G.cfg_fog ? (uint32_t)mode : 0;
    if (G.cb.inv[3] != m) { d3d_flush(); G.cb.inv[3] = m; G.dirty = 1; }
#if NFS2_DEBUG
    {
        /* every change, so each race's fog shows in the log (capped in case of a flood) */
        static long last = -1; static int logged;
        if (mode != last && logged++ < 500)
            glog("grFogMode(%ld): %s", (long)mode, !mode ? "fog off" : !G.cfg_fog ? "not drawn (Fog=0)" : mode == 2 ? "table fog drawn" : "only table fog (2) is drawn");
        last = mode;
    }
#endif
    UNLOCK();
}

void GAPI grFogColorValue(FxU32 c)
{
    float r = ((c >> 16) & 255) / 255.0f, g = ((c >> 8) & 255) / 255.0f, b = (c & 255) / 255.0f;
    LOCK();
    if (r != G.cb.fogColor[0] || g != G.cb.fogColor[1] || b != G.cb.fogColor[2]) {
#if NFS2_DEBUG
        static int logged;      /* per-track colour at each race start */
        if (logged++ < 500) glog("grFogColorValue(%08lx)", (unsigned long)c);
#endif
        d3d_flush();
        G.cb.fogColor[0] = r; G.cb.fogColor[1] = g; G.cb.fogColor[2] = b;
        G.dirty = 1;
    }
    UNLOCK();
}

void GAPI grFogTable(const FxU8 *table)
{
    int i, changed = 0;
    if (!table) return;
    LOCK();
    for (i = 0; i < 64; i++) if (G.cb.fogTab[i] != table[i] / 255.0f) { changed = 1; break; }
    if (changed) {
        d3d_flush();
        for (i = 0; i < 64; i++) G.cb.fogTab[i] = table[i] / 255.0f;
        G.dirty = 1;
    }
    UNLOCK();
}

/* Glide 2 fog utilities, as documented in the Glide 2 reference: the fog table's 64 entries stand
 * for fixed distances w (four steps per power of two, from w = 1 up to w = 2^18 / 5), and
 * guFogGenerateExp fills the table with exponential fog, 1 - e^(-density * w), scaled so the
 * farthest entry is full fog (255). */
float GAPI guFogTableIndexToW(int i)
{
    return (float)(pow(2.0, 3.0 + (double)(i >> 2)) / (8 - (i & 3)));
}

static float exp_haze(float density, int entry)
{
    return 1.0f - (float)exp(-(density * guFogTableIndexToW(entry)));
}

void GAPI guFogGenerateExp(FxU8 *table, float density)
{
    float full, h;
    int e;
    if (!table) return;
    full = 1.0f / exp_haze(density, 63);
    for (e = 0; e < 64; e++) {
        h = exp_haze(density, e) * full;
        table[e] = (FxU8)((h < 0.0f ? 0.0f : h > 1.0f ? 1.0f : h) * 255.0f);
    }
}

void GAPI grGammaCorrectionValue(float v)
{
    LOCK();
    G.gamma = v;
    glog("grGammaCorrectionValue(%.2f)", v);
    UNLOCK();
}

/* ------------------------------------------------------------------------- */
/* textures                                                                  */
/* ------------------------------------------------------------------------- */
FxU32 GAPI grTexMinAddress(FxI32 tmu) { (void)tmu; return 0; }
FxU32 GAPI grTexMaxAddress(FxI32 tmu) { (void)tmu; return TMU_MEM_SIZE - 8; }

FxU32 GAPI grTexCalcMemRequired(FxI32 smallLod, FxI32 largeLod, FxI32 aspect, FxI32 format)
{
    return tex_mem_required(smallLod, largeLod, aspect, format);
}

FxU32 GAPI grTexTextureMemRequired(FxU32 evenOdd, GrTexInfo *info)
{
    (void)evenOdd;
    return info ? tex_mem_required(info->smallLod, info->largeLod, info->aspectRatio, info->format) : 0;
}

void GAPI grTexDownloadMipMap(FxI32 tmu, FxU32 start, FxU32 evenOdd, GrTexInfo *info)
{
    FxU32 size;
    (void)evenOdd;
    if (tmu < 0 || tmu >= NUM_TMUS || !info || !info->data) return;
    LOCK();
    FSI(g_fs.tex_dl++);
    size = tex_mem_required(info->smallLod, info->largeLod, info->aspectRatio, info->format);
    if (start + size <= TMU_MEM_SIZE && G.tmu_mem[tmu]) {
        /* source data is the levels packed without padding; copy each level to its padded slot */
        const uint8_t *src = (const uint8_t *)info->data;
        FxU32 off = start;
        FxI32 lod;
        for (lod = info->largeLod; lod <= info->smallLod; lod++) {
            int w, h;
            FxU32 raw, slot;
            tex_dims(lod, info->aspectRatio, &w, &h);
            raw = (FxU32)(w * h * tex_bpp(info->format));
            slot = tex_level_bytes(w, h, info->format);
            memcpy(G.tmu_mem[tmu] + off, src, raw);
            src += raw;
            off += slot;
        }
        d3d_tex_invalidate(tmu, start, size);
    } else {
        glog("grTexDownloadMipMap: address 0x%lx + %lu outside texture memory", (unsigned long)start, (unsigned long)size);
    }
    UNLOCK();
}

void GAPI grTexDownloadMipMapLevelPartial(FxI32 tmu, FxU32 start, FxI32 thisLod, FxI32 largeLod, FxI32 aspect,
                                          FxI32 format, FxU32 evenOdd, void *data, int first, int last)
{
    FxU32 off = start;
    FxI32 lod;
    int w, h, bpp = tex_bpp(format);
    (void)evenOdd;
    if (tmu < 0 || tmu >= NUM_TMUS || !data) return;
    LOCK();
    for (lod = largeLod; lod < thisLod; lod++) {
        tex_dims(lod, aspect, &w, &h);
        off += tex_level_bytes(w, h, format);
    }
    tex_dims(thisLod, aspect, &w, &h);
    if (first < 0) first = 0;
    if (last >= h) last = h - 1;
    if (off + tex_level_bytes(w, h, format) <= TMU_MEM_SIZE && G.tmu_mem[tmu] && last >= first) {
        memcpy(G.tmu_mem[tmu] + off + (FxU32)(first * w * bpp), data, (size_t)(last - first + 1) * w * bpp);
        d3d_tex_invalidate(tmu, start, tex_mem_required(thisLod, largeLod, aspect, format));
    }
    UNLOCK();
}

void GAPI grTexDownloadMipMapLevel(FxI32 tmu, FxU32 start, FxI32 thisLod, FxI32 largeLod, FxI32 aspect,
                                   FxI32 format, FxU32 evenOdd, void *data)
{
    int w, h;
    tex_dims(thisLod, aspect, &w, &h);
    grTexDownloadMipMapLevelPartial(tmu, start, thisLod, largeLod, aspect, format, evenOdd, data, 0, h - 1);
}

void GAPI grTexSource(FxI32 tmu, FxU32 start, FxU32 evenOdd, GrTexInfo *info)
{
    TexEntry *e;
    (void)evenOdd;
    if (tmu < 0 || tmu >= NUM_TMUS || !info) return;
    LOCK();
    e = d3d_tex_get(tmu, start, info);
    if (e != G.bound[tmu]) {
        d3d_flush();
        G.bound[tmu] = e;
        G.dirty = 1;
    }
    UNLOCK();
}

void GAPI grTexDownloadTable(FxI32 tmu, FxI32 type, void *data)
{
    if (!data) return;
    LOCK();
    if (type == GR_TEXTABLE_PALETTE) {
        if (tmu >= 0 && tmu < NUM_TMUS && memcmp(G.palette[tmu], data, 1024)) {
            memcpy(G.palette[tmu], data, 1024);
            G.palette_dirty[tmu] = 1;
        }
    } else {
        static int logged;
        if (!logged++) glog("grTexDownloadTable: NCC tables (YIQ textures) are not supported yet");
    }
    UNLOCK();
}

void GAPI grTexDownloadTablePartial(FxI32 tmu, FxI32 type, void *data, int start, int end)
{
    if (!data || type != GR_TEXTABLE_PALETTE || tmu < 0 || tmu >= NUM_TMUS) return;
    LOCK();
    if (start < 0) start = 0;
    if (end > 255) end = 255;
    if (end >= start) {
        memcpy(&G.palette[tmu][start], (FxU32 *)data + start, (size_t)(end - start + 1) * 4);
        G.palette_dirty[tmu] = 1;
    }
    UNLOCK();
}

void GAPI grTexFilterMode(FxI32 tmu, FxI32 minf, FxI32 magf)
{
    if (tmu < 0 || tmu >= NUM_TMUS) return;
    LOCK();
    if (minf != G.tex_filter_min[tmu] || magf != G.tex_filter_mag[tmu]) {
        d3d_flush(); G.tex_filter_min[tmu] = minf; G.tex_filter_mag[tmu] = magf; G.dirty = 1;
    }
    UNLOCK();
}

void GAPI grTexClampMode(FxI32 tmu, FxI32 s, FxI32 t)
{
    if (tmu < 0 || tmu >= NUM_TMUS) return;
    LOCK();
    if (s != G.tex_clamp_s[tmu] || t != G.tex_clamp_t[tmu]) {
        d3d_flush(); G.tex_clamp_s[tmu] = s; G.tex_clamp_t[tmu] = t; G.dirty = 1;
    }
    UNLOCK();
}

void GAPI grTexMipMapMode(FxI32 tmu, FxI32 mode, FxBool lodBlend)
{
    (void)lodBlend;
    if (tmu < 0 || tmu >= NUM_TMUS) return;
    LOCK();
    if (mode != G.tex_mipmode[tmu]) { d3d_flush(); G.tex_mipmode[tmu] = mode; G.dirty = 1; }
    UNLOCK();
}

void GAPI grTexLodBiasValue(FxI32 tmu, float bias)
{
    if (tmu < 0 || tmu >= NUM_TMUS) return;
    LOCK();
    if (bias != G.tex_lodbias[tmu]) { d3d_flush(); G.tex_lodbias[tmu] = bias; G.dirty = 1; }
    UNLOCK();
}

/* ------------------------------------------------------------------------- */
/* linear frame buffer                                                       */
/* ------------------------------------------------------------------------- */
static uint16_t to565(uint32_t argb)
{
    return (uint16_t)(((argb >> 8) & 0xF800) | ((argb >> 5) & 0x07E0) | ((argb >> 3) & 0x001F));
}

FxBool GAPI grLfbLock(FxI32 type, FxI32 buffer, FxI32 writeMode, FxI32 origin, FxBool pipeline, GrLfbInfo_t *info)
{
    int buf;
    static int logged_mode, logged_aux;
    (void)origin; (void)pipeline;
    if (!info) return 0;
    LOCK();
    if (buffer == GR_BUFFER_AUXBUFFER) {
        if (!logged_aux++) glog("grLfbLock on the aux (depth) buffer: returning a scratch buffer");
        info->lfbPtr = G.lock_conv;
        info->strideInBytes = FB_W * 2;
        info->writeMode = GR_LFBWRITEMODE_ZA16;
        info->origin = GR_ORIGIN_UPPER_LEFT;
        G.lock_count++;
        UNLOCK();
        return 1;
    }
    buf = buffer == GR_BUFFER_FRONTBUFFER ? 0 : 1;
    FSI(g_fs.lfb_lock[buf]++);
    if (G.open) {
        d3d_flush();
        if (G.gpu_newer[buf]) d3d_lfb_sync_to_shadow(buf);
    }
    info->origin = GR_ORIGIN_UPPER_LEFT;
    if (type == GR_LFB_WRITE_ONLY && writeMode != GR_LFBWRITEMODE_565 && writeMode != GR_LFBWRITEMODE_ANY) {
        /* other write formats go to a scratch buffer and are converted on unlock */
        int bpp = (writeMode == GR_LFBWRITEMODE_888 || writeMode == GR_LFBWRITEMODE_8888) ? 4 : 2;
        if (!logged_mode++) glog("grLfbLock: write mode %ld (converted on unlock)", (long)writeMode);
        info->lfbPtr = G.lock_conv;
        info->strideInBytes = FB_W * bpp;
        info->writeMode = writeMode;
        G.lock_write_mode = writeMode;
        /* start from the current image so untouched pixels survive */
        if (bpp == 4) {
            int i;
            uint32_t *d = (uint32_t *)G.lock_conv;
            for (i = 0; i < FB_W * FB_H; i++) {
                uint16_t p = G.shadow[buf][i];
                d[i] = 0xFF000000u | ((p & 0xF800u) << 8) | ((p & 0x07E0u) << 5) | ((p & 0x001Fu) << 3);
            }
        } else {
            int i;
            uint16_t *d = (uint16_t *)G.lock_conv;
            for (i = 0; i < FB_W * FB_H; i++) {
                uint16_t p = G.shadow[buf][i];
                d[i] = (uint16_t)(0x8000u | ((p & 0xF800u) >> 1) | ((p & 0x07C0u) >> 1) | (p & 0x1Fu));
            }
        }
    } else {
        info->lfbPtr = G.shadow[buf];
        info->strideInBytes = FB_W * 2;
        info->writeMode = GR_LFBWRITEMODE_565;
        G.lock_write_mode = GR_LFBWRITEMODE_565;
    }
    if (type == GR_LFB_WRITE_ONLY) G.lock_write_buffer = buf;
    G.lock_count++;
    UNLOCK();
    return 1;
}

FxBool GAPI grLfbUnlock(FxI32 type, FxI32 buffer)
{
    int buf = buffer == GR_BUFFER_FRONTBUFFER ? 0 : 1;
    LOCK();
    if (G.lock_count > 0) G.lock_count--;
    if (buffer != GR_BUFFER_AUXBUFFER && type == GR_LFB_WRITE_ONLY) {
        if (G.lock_write_mode != GR_LFBWRITEMODE_565) {
            int i;
            if (G.lock_write_mode == GR_LFBWRITEMODE_888 || G.lock_write_mode == GR_LFBWRITEMODE_8888) {
                const uint32_t *s = (const uint32_t *)G.lock_conv;
                for (i = 0; i < FB_W * FB_H; i++) G.shadow[buf][i] = to565(s[i]);
            } else {
                const uint16_t *s = (const uint16_t *)G.lock_conv;
                for (i = 0; i < FB_W * FB_H; i++) {
                    uint16_t p = s[i];   /* 555 / 1555 */
                    G.shadow[buf][i] = (uint16_t)(((p & 0x7C00u) << 1) | ((p & 0x03E0u) << 1) | (p & 0x1Fu));
                }
            }
            G.lock_write_mode = GR_LFBWRITEMODE_565;
        }
#if NFS2_DEBUG
        double t0 = gnow_ms();
        g_fs.lfb_unlock_w[buf]++;
#endif
        if (G.open) d3d_lfb_upload(buf, 0, 0, FB_W, FB_H);
        if (buf == 0) {
            G.front_dirty = 1;
            d3d_present_front_if_needed(0);
        }
        FSI(g_fs.unlock_ms += gnow_ms() - t0);
    }
    UNLOCK();
    return 1;
}

FxBool GAPI grLfbReadRegion(FxI32 src, FxU32 x, FxU32 y, FxU32 w, FxU32 h, FxU32 stride, void *dst)
{
    int buf = src == GR_BUFFER_FRONTBUFFER ? 0 : 1;
    FxU32 row;
    if (src == GR_BUFFER_AUXBUFFER || !dst || x + w > FB_W || y + h > FB_H) return 0;
    LOCK();
    FSI(g_fs.read_region++);
    if (G.open) { d3d_flush(); if (G.gpu_newer[buf] || G.shadow_ck[buf] != lfb_ck()) d3d_lfb_sync_to_shadow(buf); }
    for (row = 0; row < h; row++)
        memcpy((uint8_t *)dst + row * stride, G.shadow[buf] + (y + row) * FB_W + x, w * 2);
    UNLOCK();
    return 1;
}

FxBool GAPI grLfbWriteRegion(FxI32 dstbuf, FxU32 x, FxU32 y, FxI32 fmt, FxU32 w, FxU32 h, FxI32 stride, void *src)
{
    int buf = dstbuf == GR_BUFFER_FRONTBUFFER ? 0 : 1;
    FxU32 row, col;
    if (dstbuf == GR_BUFFER_AUXBUFFER || !src || x + w > FB_W || y + h > FB_H) return 0;
    FSI(g_fs.write_region++);
    LOCK();
    if (G.open) { d3d_flush(); if (G.gpu_newer[buf] || G.shadow_ck[buf] != lfb_ck()) d3d_lfb_sync_to_shadow(buf); }
    for (row = 0; row < h; row++) {
        uint16_t *d = G.shadow[buf] + (y + row) * FB_W + x;
        const uint8_t *s = (const uint8_t *)src + row * stride;
        if (fmt == GR_LFBWRITEMODE_565) memcpy(d, s, w * 2);
        else if (fmt == GR_LFBWRITEMODE_888 || fmt == GR_LFBWRITEMODE_8888)
            for (col = 0; col < w; col++) d[col] = to565(((const uint32_t *)s)[col]);
        else
            for (col = 0; col < w; col++) {
                uint16_t p = ((const uint16_t *)s)[col];
                d[col] = (uint16_t)(((p & 0x7C00u) << 1) | ((p & 0x03E0u) << 1) | (p & 0x1Fu));
            }
    }
    if (G.open) d3d_lfb_upload(buf, x, y, w, h);
    if (buf == 0) { G.front_dirty = 1; d3d_present_front_if_needed(0); }
    UNLOCK();
    return 1;
}

FxBool GAPI guFbReadRegion(int x, int y, int w, int h, void *dst, int stride)
{
    return grLfbReadRegion(G.render_buffer == 0 ? 0 : 1, x, y, w, h, stride, dst);
}

FxBool GAPI guFbWriteRegion(int x, int y, int w, int h, void *src, int stride)
{
    return grLfbWriteRegion(G.render_buffer == 0 ? 0 : 1, x, y, GR_LFBWRITEMODE_565, w, h, stride, src);
}

/* ------------------------------------------------------------------------- */
/* DLL entry                                                                 */
/* ------------------------------------------------------------------------- */
BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        char *s, path[MAX_PATH];
        SYSTEMTIME st;
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&g_lock);
        QueryPerformanceFrequency(&g_qpf);
        QueryPerformanceCounter(&g_qpc0);
        GetModuleFileNameA(inst, g_dir, sizeof g_dir);
        s = strrchr(g_dir, '\\');
        if (s) s[1] = 0;
        load_config();
        if (G.cfg_log) {
            _snprintf(path, sizeof path, "%slogs", g_dir);
            CreateDirectoryA(path, NULL);
            _snprintf(path, sizeof path, "%slogs\\nfs2glide.log", g_dir);
            /* appended: one section per run (each starts with ----), so a run that hung is not
               overwritten by the next; the game loads us more than once per run */
            g_logf = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        }
        GetLocalTime(&st);
        {
            char pc[64]; DWORD n = sizeof pc;
            if (!GetComputerNameA(pc, &n)) strcpy(pc, "?");
            glog("---- nfs2glide (Direct3D 11) " NFS2_VERSION_LINE " loaded %04d-%02d-%02d %02d:%02d:%02d, pc %s ----",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, pc);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        glog("unloading%s", reserved ? " (process exit)" : "");
#if NFS2_DEBUG
        if (!reserved) watch_stop();
#endif
        if (!reserved) {
            /* FreeLibrary after the detect pass: release everything */
            win_detach();
            d3d_close();
            d3d_release_textures();
        }
        if (g_logf != INVALID_HANDLE_VALUE) CloseHandle(g_logf);
        g_logf = INVALID_HANDLE_VALUE;
    }
    return TRUE;
}
