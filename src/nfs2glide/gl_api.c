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
 *   VSync=0         no vsync (own 60 frames a second pacing only)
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
    G.cfg_fog = 1;                         /* the game's own table fog, as on a Voodoo */
    G.cfg_hud_clamp = 1;                   /* no outlines round HUD pictures at high resolution (hud_clamp) */
    G.cfg_gamma = 1.0f;
    G.cfg_windowed = cfg_int(ini, "Windowed", 0) != 0;
    G.cfg_vsync = cfg_int(ini, "VSync", 1) != 0;
    if (G.cfg_windowed) {                  /* window size; full screen always uses the desktop */
        G.cfg_width = cfg_int(ini, "Width", 0);
        G.cfg_height = cfg_int(ini, "Height", 0);
    }
    if (!NFS2_DEBUG) return;
    /* Width and Height are the window size only, in every build (full screen always uses the
     * desktop's 4:3 size). */
    G.cfg_fps_limit = cfg_int(ini, "FrameLimit", 60);
    G.cfg_linear = cfg_int(ini, "LinearScaling", 1);
    G.cfg_menu_linear = cfg_int(ini, "LinearLfb", 1);
    G.cfg_cull_invert = cfg_int(ini, "CullInvert", 0);
    G.cfg_log = cfg_int(ini, "Log", 1);
    G.cfg_dump_frame = cfg_int(ini, "DumpFrame", 0);
    G.cfg_fog = cfg_int(ini, "Fog", 1);    /* Fog=0: off, for comparisons */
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

static void conv(const GrVertex *s, GVtx *d)
{
    float x = s->x, y = s->y;
    /* Some Glide games add 3<<18 to x/y to snap them to 1/16 pixel. */
    if (x >= 524288.0f) { x -= 786432.0f; if (!G.snap_seen) { G.snap_seen = 1; glog("vertex snapping offset detected"); } }
    if (y >= 524288.0f) y -= 786432.0f;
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

static void tri(const GrVertex *a, const GrVertex *b, const GrVertex *c)
{
    GVtx v[3];
    if (culled(a, b, c)) return;
    palettes_update();
    conv(a, &v[0]); conv(b, &v[1]); conv(c, &v[2]);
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
        conv(&p[0], &v[0]); conv(&p[1], &v[1]); conv(&p[2], &v[2]);
        conv(&p[0], &v[3]); conv(&p[2], &v[4]); conv(&p[3], &v[5]);
        d3d_add_tris(v, 6);
    }
}

static void line(const GrVertex *a, const GrVertex *b)
{
    float dx = b->x - a->x, dy = b->y - a->y;
    if (fabsf(dx) >= fabsf(dy)) quad_from(a, b, 0.0f, 0.5f);   /* x-major: widen in y */
    else quad_from(a, b, 0.5f, 0.0f);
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
    if (G.open) d3d_clear(color, alpha, depth);
    UNLOCK();
}

#if NFS2_DEBUG
/* Debug: frame timing once a minute, so smoothness and game speed can be checked from the log
 * (for testing). Time between the game's buffer swaps; loading screens show as long
 * frames, so the count over 100 ms is mostly loading. */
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
    if (now - minute_start >= 60000.0) {
        double secs = (now - minute_start) / 1000.0;
        glog("last minute: %u frames (%.1f a second), longest %.0f ms, %u over 34 ms, %u over 100 ms",
             frames, frames / secs, longest, over34, over100);
        minute_start = now; frames = over34 = over100 = 0; longest = 0;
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
    if (G.open) d3d_swap(interval);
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
    uint32_t m = G.cfg_fog ? (uint32_t)mode : 0;
    LOCK();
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
        if (G.open) d3d_lfb_upload(buf, 0, 0, FB_W, FB_H);
        if (buf == 0) {
            G.front_dirty = 1;
            d3d_present_front_if_needed(0);
        }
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
    if (G.open) { d3d_flush(); if (G.gpu_newer[buf]) d3d_lfb_sync_to_shadow(buf); }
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
    LOCK();
    if (G.open) { d3d_flush(); if (G.gpu_newer[buf]) d3d_lfb_sync_to_shadow(buf); }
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
