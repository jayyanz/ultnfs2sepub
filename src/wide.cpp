// Widescreen (Hor+) on screens wider than 4:3, through nfs2glide.dll. Windows NT only: applied with the
// other Windows 11 patches (compat.cpp), never on Windows 9x, so real 3dfx Glide stays 4:3.
//
// The game keeps drawing into its 640x480 screen, so its clip area stays inside the screen. Only the
// main view's horizontal projection scale is made smaller, by k = (4:3) / (screen aspect), and
// nfs2glide.dll stretches that view across the whole wide picture, which makes the pixels square again:
// the middle of the picture is the 4:3 picture, with more to each side. Everything else (mirror, HUD,
// map, menus) stays in a centred 4:3 box. nfs2glide.dll gives k and is told which view is being drawn.
// Without nfs2glide.dll (or with Widescreen=0) k is 1 and nothing changes. The wrapper is also told
// which view is drawn (mirror, HUD, map), for the HUD's place and size on any screen.
#include "common.h"
#include "game.h"

#define W_VIEWFN     0x46de80u   // builds and draws one view: eax view (0 main, 1 mirror, 2 HUD, 3 map), edx player, one stack argument
#define W_PROJFN     0x47ed40u   // view window and projection
#define W_PROJ_MAIN  0x47ec8fu   // one-player main view: "call 0x47ed40"
#define W_PROJ_SPLIT 0x47ec35u   // split screen, each player's view: "call 0x47ed40"
#define W_CAM5FN     0x44c150u   // camera that sets its own projection (with a zoom); the view set-up leaves it alone
#define W_CAM5_CALL  0x44b165u   // camera switch: "call 0x44c150"
#define W_SX         0x4d30b0u   // float: horizontal projection scale
#define W_SX_I       0x4d8a40u   // int: the same, older integer projection
#define W_SY         0x4d30b4u   // float: vertical projection scale (negative: screen y runs down)
#define W_SY_I       0x4d8a44u   // int: the same, older integer projection
#define W_HZPROJ     0x42cb80u   // horizon: projects one 17-point ring (eax in, edx out) as if every point were at one depth
#define W_QUAD_SLOT  0x4ea2d8u   // render list: the draw routine for type 6 (screen quads)
#define W_QUAD_DRAW  0x42add0u   // the game's screen quad routine (eax: the entry)
#define W_HZ_CALL1   0x42c2d6u
#define W_HZ_CALL2   0x42c2e9u
#define W_HZ_DEPTH   0x4ec9b4u   // int: the depth the ring is drawn at (from the track's horizon file)
#define W_CX         0x4d30b8u   // float: projection centre x
#define W_CY         0x4d30bcu   // float: projection centre y (240; cockpit 200, 240 - 480/12 at 0x47ec70)
#define W_CLIP_BOT   0x4efbbcu   // float: clip area bottom edge (polygon clipper), set by 0x431f50
#define W_CLIP_BOT2  0x4efbdcu   // float: the same bottom edge (clip codes)
#define W_SCROFF     0x4d3084u   // int: screen offset x added to every projected point
#define W_POOL_BASE  0x5200a4u   // render list pool: base, next free, limit in bytes
#define W_POOL_NEXT  0x5200a8u
#define W_POOL_LIMIT 0x520094u

// the eight calls of the view routine in the frame's view loop (0x46dc90), one player and split screen
static const u32 k_view_sites[8] = { 0x46dcbbu, 0x46dd08u, 0x46dd1au, 0x46dd2cu, 0x46dd9au, 0x46ddacu, 0x46ddcau, 0x46dddcu };

extern "C" {
volatile u32 g_wview_orig = W_VIEWFN, g_wproj_orig = W_PROJFN, g_wcam5_orig = W_CAM5FN, g_whz_orig = W_HZPROJ;
volatile u32 g_wproj_ret;
}
typedef int (__cdecl *wide_k_fn)(void);
typedef void (__cdecl *wide_layer_fn)(int);
static wide_k_fn g_wk, g_wck_oy;
static wide_layer_fn g_wlayer;
typedef void (__cdecl *wide_sprite_fn)(int);
extern "C" { wide_sprite_fn g_wsprite; u32 g_wquad_orig; void ult_wquad_entry(void); }
typedef int (__cdecl *wide_ck43_fn)(int);
static wide_ck43_fn g_wck43;   // CockpitView=4:3 (nfs2glide.dll)
static wide_k_fn g_wfov;        // FieldOfView (nfs2glide.dll): 0 the game's, else degrees across a 4:3 picture
static int g_wfound;            // 0 not looked yet, 1 found, -1 not there
static int g_wlast_k = 0x10000;

static void find_wrapper(void)
{
    if (g_wfound) return;
    HMODULE h = GetModuleHandleA("nfs2glide.dll");
    if (h) {
        g_wk = (wide_k_fn)GetProcAddress(h, "nfs2glide_wide_k");
        g_wlayer = (wide_layer_fn)GetProcAddress(h, "nfs2glide_layer");
        g_wck_oy = (wide_k_fn)GetProcAddress(h, "nfs2glide_cockpit_oy");
        g_wsprite = (wide_sprite_fn)GetProcAddress(h, "nfs2glide_sprite");
        g_wck43 = (wide_ck43_fn)GetProcAddress(h, "nfs2glide_cockpit_43");
        g_wfov = (wide_k_fn)GetProcAddress(h, "nfs2glide_fov");
    }
    g_wfound = g_wk && g_wlayer ? 1 : -1;
    if (g_wfound < 0) ult_log("widescreen: nfs2glide.dll %s: 4:3 as before", h ? "has no widescreen exports" : "not loaded");
}

static int split_screen(void) { return GAME_I32(G_SPLIT) == 1; }
static int g_wide_now;          // the one-player main view is being drawn wide (k < 1)
extern "C" int ult_dash_shown(void), ult_mirror_active(void);
// Cockpit drop-down: the dash art is drawn across the whole width (scale s = 1/k, so it is taller
// than the screen), moved up by nfs2glide.dll's offset (CockpitRaise 100: the art's horizon, y 200,
// stays at 200, so the art is cropped at the top and bottom), and the view centre follows the art's
// horizon (y 200 -> 200 s + offset), so the road still meets the dash where it did. Set per frame by the main
// view's projection; the dash and its mirror are drawn in nfs2glide.dll's cockpit layer (5).
static int g_wide_cockpit;
static int g_cur_view = -1;     // the view being drawn (0 main, 1 mirror, 2 HUD, 3 map), -1 between views
static int g_in_cam5;           // the zoom camera's own projection (keeps the game's view angle)
static double g_hz_e = 1.0;     // the main view's horizontal scale against the game's 90 degrees (k x field of view)
// the view being drawn: its picture's width against the game's 90 degrees (16.16; k x field of view, any
// view whose projection was widened), for the edge tests (world.cpp); 0x10000 at 4:3
extern "C" { volatile int g_view_e16 = 0x10000; }
// the view being drawn: the Hor+ factor alone (16.16, k; 0x10000 at 4:3 or when not widened), for the
// effect sprites below (the field of view scales both directions alike, so it is left out)
static int g_view_k16 = 0x10000;

// Field of view (FieldOfView in nfs2glide.ini, 70 to 110 degrees across a 4:3 picture; the game's is 90,
// set at 0x47ec89 "push 0x5a"): both projection scales of the one-player main view times
// tan(45) / tan(fov / 2), so the picture keeps its shape. Not the cockpit view (its art and its road
// meet at the game's angle), the zoom camera (its own zoom), the mirror or split screen.
static double fov_mul(void)
{
    if (!g_wfov || g_in_cam5 || g_cur_view != 0 || split_screen() || ult_dash_shown()) return 1.0;
    int d = g_wfov();
    if (d < 70 || d > 110 || d == 90) return 1.0;
    static const double t[41] = {   // tan(d / 2) for d = 70..110
        0.70020754, 0.71329307, 0.72654253, 0.73996108, 0.75355405, 0.76732699, 0.78128563, 0.79543592,
        0.80978403, 0.82433639, 0.83909963, 0.85408069, 0.86928674, 0.88472526, 0.90040404, 0.91633117,
        0.93251509, 0.94896457, 0.96568877, 0.98269726, 1.00000000, 1.01760739, 1.03553031, 1.05378013,
        1.07236871, 1.09130850, 1.11061251, 1.13029439, 1.15036841, 1.17084957, 1.19175359, 1.21309700,
        1.23489716, 1.25717230, 1.27994163, 1.30322537, 1.32704482, 1.35142244, 1.37638192, 1.40194829,
        1.42814801 };
    return 1.0 / t[d - 70];
}

// horizontal projection scale times k (16.16); one player only for now
extern "C" void __attribute__((used)) ult_wide_proj(void)
{
    find_wrapper();
    if (g_wfound < 0) return;
    int k = g_wk();
    if (k != g_wlast_k) {
        g_wlast_k = k;
        ult_log("widescreen: horizontal projection x %d/65536%s", k, k == 0x10000 ? " (4:3)" : "");
    }
    if (g_cur_view == 0) {
        g_wide_cockpit = 0;
        // CockpitView=4:3: the cockpit view keeps the game's 4:3 projection and nfs2glide.dll draws the
        // whole frame in the 4:3 box (the main view as a 2D layer), as with Widescreen=0
        if (g_wck43 && g_wck43(ult_dash_shown())) {
            g_wide_now = 0;
            g_wlayer(0);
#ifdef ULT_DEBUG
            static int logged43;
            if (!logged43++) ult_log("widescreen: cockpit view 4:3 (CockpitView=4:3), other views wide");
#endif
            return;
        }
    }
    double m = fov_mul();
    if (g_cur_view == 0 && !g_in_cam5) {
        g_hz_e = (k > 0 && k < 0x10000 ? (double)k / 65536.0 : 1.0) * m;
        static double logged_m;
        if (m != logged_m) {
            logged_m = m;
            ult_log("field of view: %d degrees across 4:3 (FieldOfView), projection x %d/1000", m != 1.0 ? g_wfov() : 90, (int)(m * 1000.0 + 0.5));
        }
    }
    {
        double e = (k > 0 && k < 0x10000 ? (double)k / 65536.0 : 1.0) * m;
        g_view_e16 = e > 0.0 && e < 1.0 ? (int)(e * 65536.0) : 0x10000;
    }
    g_view_k16 = k > 0 && k < 0x10000 ? k : 0x10000;
    if (m != 1.0) {
        GAME_F32(W_SX) = (float)(GAME_F32(W_SX) * m);
        GAME_F32(W_SY) = (float)(GAME_F32(W_SY) * m);
        GAME_I32(W_SX_I) = (int)(GAME_I32(W_SX_I) * m + 0.5);
        GAME_I32(W_SY_I) = (int)(GAME_I32(W_SY_I) * m + 0.5);
    }
    if (k <= 0 || k >= 0x10000) return;
    float f = (float)k / 65536.0f;
    GAME_F32(W_SX) = GAME_F32(W_SX) * f;
    GAME_I32(W_SX_I) = (int)((float)GAME_I32(W_SX_I) * f);
    if (g_cur_view == 0 && ult_dash_shown()) {   // the view set-up also runs for the other views
        float s = 65536.0f / (float)k;
        float cy = GAME_F32(W_CY);
        GAME_F32(W_CY) = cy * s + (g_wck_oy ? (float)g_wck_oy() / 65536.0f : 0.0f);   // CockpitRaise
        // the cockpit's 3D window ends at y 440 (-40..440, top moved to 0 by clip.cpp); the art's window
        // edge now lies lower, so the 3D view runs to the bottom of the screen (the dash covers the rest)
        GAME_F32(W_CLIP_BOT) = 480.0f;
        GAME_F32(W_CLIP_BOT2) = 480.0f;
        g_wide_cockpit = 1;
        g_wlayer(0x101);                    // the main view's clip window (the art's window) placed like the art
#ifdef ULT_DEBUG
        static int logged;
        if (!logged++) ult_log("widescreen: cockpit drop-down, art x%d/1000 from the top, view centre y %d -> %d",
                               (int)(s * 1000.0f), (int)cy, (int)GAME_F32(W_CY));
#endif
    }
}

extern "C" void __attribute__((used)) ult_wide_cam5(void)
{
    g_in_cam5 = 1;
    ult_wide_proj();
    g_in_cam5 = 0;
}

// around the dash draw (dash.cpp): the cockpit layer while the drop-down is on
// (otherwise a plain 2D layer, so a HudScale other than 1.0 never scales the dash with the HUD: the
// 4:3 cockpit view and Widescreen=0)
extern "C" int ult_wide_cockpit_begin(void)
{
    if (g_wfound <= 0 || !ult_dash_shown()) return 0;
    g_wlayer(g_wide_cockpit ? 5 : 0);
    return 1;
}
extern "C" void ult_wide_cockpit_end(void) { g_wlayer(3); }

// widescreen in use: nfs2glide.dll found and the picture wider than 4:3
extern "C" int ult_wide_active(void) { return g_wfound > 0 && g_wlast_k < 0x10000; }
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
// for debug/worldmeasure.cpp: the view being drawn
extern "C" int ult_wide_view_now(void) { return g_cur_view; }
#endif

#ifdef ULT_DEBUG
static u32 g_pool_race, g_pool_all;
#endif

extern "C" void __attribute__((used)) ult_wide_view(int view, int player)
{
    (void)player;
    find_wrapper();
    g_cur_view = view;
    int main_view = view == 0;
    // layers for nfs2glide.dll: 1 main view, 2 mirror, 3 HUD, 4 map; split screen: 0 (the 4:3 layout, for now)
    // the cockpit's mirror (moved onto the dash glass) goes with the dash: layer 5 (the drop-down), else 0
    // split screen: each player's 3D view across the whole width, their HUD placed within their half (0x200)
    if (g_wfound > 0) g_wlayer(split_screen() ? (view == 0 ? 1 : view == 2 ? 0x203 : 0) : view == 1 && ult_mirror_active() ? (g_wide_cockpit ? 5 : 0)
                               : view >= 0 && view <= 3 ? view + 1 : 0);
    g_wide_now = g_wfound > 0 && main_view && g_wk() < 0x10000;
    g_hz_e = 1.0;
    g_view_e16 = 0x10000;
    g_view_k16 = 0x10000;
    // The render list's screen quads (type 6: rain streaks, snowflakes, drops on the screen, all made by the
    // weather code at 0x434000..0x435900 and sized in screen pixels): drawn through our wrapper so
    // nfs2glide.dll keeps their 4:3 shape. The slot is the game's data, filled once at start-up.
    if (g_wfound > 0 && g_wsprite && GAME_U32(W_QUAD_SLOT) == W_QUAD_DRAW) {
        g_wquad_orig = W_QUAD_DRAW;
        *(volatile u32 *)W_QUAD_SLOT = (u32)(void *)ult_wquad_entry;
        ult_log("widescreen: screen quads (weather) drawn at their 4:3 shape");
    }
}

extern "C" void __attribute__((used)) ult_wide_view_end(void)
{
    g_wide_now = 0;
    g_view_k16 = 0x10000;
    g_cur_view = -1;
    if (g_wfound > 0) g_wlayer(0);
#ifdef ULT_DEBUG
    // render list pool used by the view just drawn (the game resets it for each view)
    u32 base = GAME_U32(W_POOL_BASE), next = GAME_U32(W_POOL_NEXT);
    if (base && next >= base && next - base < 0x1000000u && next - base > g_pool_race) g_pool_race = next - base;
#endif
}

#ifdef ULT_DEBUG
// race end (dash unload): render list pool peak of the race, per view
void ult_wide_race_end(void)
{
    if (!g_pool_race) return;
    if (g_pool_race > g_pool_all) g_pool_all = g_pool_race;
    ult_log("render pool: race peak %lu of %lu bytes (%lu%%); session peak %lu", (unsigned long)g_pool_race,
            (unsigned long)GAME_U32(W_POOL_LIMIT), (unsigned long)(g_pool_race * 100u / (GAME_U32(W_POOL_LIMIT) ? GAME_U32(W_POOL_LIMIT) : 1)),
            (unsigned long)g_pool_all);
    g_pool_race = 0;
}
#endif

// the render list's screen quad routine (type 6), wrapped: nfs2glide.dll told while it draws
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_wquad_entry\n"
    "_ult_wquad_entry:\n"
    "    pushad\n"
    "    push 1\n"
    "    call dword ptr [_g_wsprite]\n"
    "    add esp, 4\n"
    "    popad\n"
    "    call dword ptr [_g_wquad_orig]\n"
    "    pushad\n"
    "    push 0\n"
    "    call dword ptr [_g_wsprite]\n"
    "    add esp, 4\n"
    "    popad\n"
    "    ret\n"
    ".att_syntax prefix\n"
);

// ---- horizon ----
// The horizon backdrop (a ring of panels with its haze colours and far hills) is projected as if every
// ring point were at one fixed depth, so a point's screen offset follows the sine of its direction:
// it reaches the 4:3 edge but never goes further than about 56 degrees with the wide projection, and
// the sides of a wide picture had no horizon. While the main view is drawn wide, points beyond 45
// degrees are placed as the rest of the scene is (by the tangent of their direction), continuing from
// where the original mapping puts the 45 degree point; within 45 degrees nothing changes.
static inline double fp_atan2(double y, double x)
{
    double r;
    __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)");
    return r;
}
static inline double fp_sqrt(double a)
{
    double r;
    __asm__("fsqrt" : "=t"(r) : "0"(a));
    return r;
}
static inline double fp_tan(double a)
{
    double r;
    __asm__("fptan\n\tfstp %%st(0)" : "=t"(r) : "0"(a));
    return r;
}

extern "C" void __attribute__((used)) ult_wide_hz(const int *ring, int *out)
{
    if (g_cur_view != 0 || g_hz_e >= 1.0) return;   // only when the picture's edge is past 45 degrees
    int depth = GAME_I32(W_HZ_DEPTH);
    if (depth <= 0) return;
    const double Q = 0.78539816339744831;               // 45 degrees
    double sx = GAME_F32(W_SX), cx = GAME_F32(W_CX);
    int off = GAME_I32(W_SCROFF);
    double k = g_hz_e;                                   // screen half width is tan(edge) = 1/k in projection units
    double edge = fp_atan2(1.0, k);
    double amax = edge + 0.17;                           // a little past the screen edge (about 10 degrees)
    if (amax > 1.53) amax = 1.53;
    double tmax = fp_tan(amax);
    for (int i = 0; i < 17; i++) {
        double x = ring[3 * i], z = ring[3 * i + 2];
        double a = fp_atan2(x < 0 ? -x : x, z);         // 0 straight ahead, pi straight behind
        if (a <= Q) continue;
        double r = fp_sqrt(x * x + z * z) / depth;
        double t = a >= amax ? tmax : fp_tan(a);
        double d = sx * (r * 0.70710678118654752 + (t - 1.0));
        double nx = cx + (x < 0 ? -d : d);
        out[2 * i] = (int)(nx + (nx < 0 ? -0.5 : 0.5)) + off;
    }
}

// The view routine: registers as the game's, its one stack argument copied, ret 4.
// The main view's projection (stdcall, four stack arguments, ret 0x10) and the zoom camera
// (registers, plain ret): the game's routine, then the scale fix, registers as the game leaves them.
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_wview_entry\n"
    "_ult_wview_entry:\n"
    "    pushad\n"
    "    push edx\n"
    "    push eax\n"
    "    call _ult_wide_view\n"
    "    add esp, 8\n"
    "    popad\n"
    "    push dword ptr [esp + 4]\n"
    "    call dword ptr [_g_wview_orig]\n"
    "    pushad\n"
    "    call _ult_wide_view_end\n"
    "    popad\n"
    "    ret 4\n"
    ".globl _ult_wproj_entry\n"
    "_ult_wproj_entry:\n"
    "    pop dword ptr [_g_wproj_ret]\n"
    "    call dword ptr [_g_wproj_orig]\n"
    "    pushad\n"
    "    call _ult_wide_proj\n"
    "    popad\n"
    "    jmp dword ptr [_g_wproj_ret]\n"
    ".globl _ult_whz_entry\n"
    "_ult_whz_entry:\n"
    "    push edx\n"
    "    push eax\n"
    "    call dword ptr [_g_whz_orig]\n"
    "    pushad\n"
    "    push dword ptr [esp + 36]\n"         // out
    "    push dword ptr [esp + 36]\n"         // ring
    "    call _ult_wide_hz\n"
    "    add esp, 8\n"
    "    popad\n"
    "    add esp, 8\n"
    "    ret\n"
    ".globl _ult_wcam5_entry\n"
    "_ult_wcam5_entry:\n"
    "    call dword ptr [_g_wcam5_orig]\n"
    "    pushad\n"
    "    call _ult_wide_cam5\n"
    "    popad\n"
    "    ret\n"
    ".att_syntax\n");
extern "C" void ult_wview_entry(void), ult_wproj_entry(void), ult_wcam5_entry(void), ult_whz_entry(void);

// "call target" at va becomes "call fn", only if it is exactly that call
static int patch_call(u32 va, u32 target, void (*fn)(void))
{
    volatile u8 *p = (volatile u8 *)va;
    if (p[0] != 0xe8 || va + 5 + *(volatile u32 *)(va + 1) != target) return 0;
    DWORD old;
    if (!VirtualProtect((void *)va, 5, PAGE_EXECUTE_READWRITE, &old)) return 0;
    *(volatile u32 *)(va + 1) = (u32)fn - (va + 5);
    VirtualProtect((void *)va, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, 5);
    return 1;
}

// ---- wheel and effect sprites ----
// Smoke, mud, gravel, snow and grass thrown up by the wheels (the effect types at 0x432100) are flat
// sprites sized in screen pixels: 0x433060 (smoke, gravel, snow, grass) and 0x432df0 (mud) project the
// effect's centre with the view's projection (so its place already follows the wide view), then put the
// four corners round it at a size from the depth alone ([0x4efff4] / depth, the same in x and y). With the
// horizontal projection made smaller by k the sprites were left full width in the game's 640 pixels and
// stretched sideways by 1/k when the view was spread across the wide picture (32:9: 2.7 times).
// After either routine, the corners' x offsets from the centre are multiplied by k, so the
// sprite keeps its shape on any screen. Corners: x at +0xec, +0xf4, +0xfc, +0x104, y at +0x4 past each,
// in the render list item (edx); the centre's screen x is the float at +0x38 of the effect (eax).
#define W_FX_SPRITE  0x433060u
#define W_FX_MUD     0x432df0u
static const u32 k_fx_sprite_sites[7] = { 0x4321c2u, 0x43225cu, 0x43240du, 0x43248fu, 0x432533u, 0x4325bbu, 0x432643u };
#define W_FX_MUD_SITE 0x43238eu
extern "C" { volatile u32 g_wfx_sprite_orig = W_FX_SPRITE, g_wfx_mud_orig = W_FX_MUD; }
#ifdef ULT_DEBUG
static u32 g_fx_scaled;
#endif

extern "C" void __attribute__((used)) ult_wide_fx(const u8 *fx, u8 *item)
{
    int k = g_view_k16;
    if (k >= 0x10000 || !fx || !item) return;
    float cx = *(const float *)(fx + 0x38);
    float f = (float)k / 65536.0f;
    for (int i = 0; i < 4; i++) {
        int *x = (int *)(item + 0xec + 8 * i);
        float v = cx + ((float)*x - cx) * f;
        *x = (int)(v < 0.0f ? v - 0.5f : v + 0.5f);
    }
#ifdef ULT_DEBUG
    if (!g_fx_scaled++) ult_log("widescreen: wheel and effect sprites kept at their shape (width x %d/65536)", k);
#endif
}

__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_wfx_sprite_entry\n"
    "_ult_wfx_sprite_entry:\n"
    "    push edx\n"
    "    push eax\n"
    "    call dword ptr [_g_wfx_sprite_orig]\n"
    "    jmp ult_wfx_after\n"
    ".globl _ult_wfx_mud_entry\n"
    "_ult_wfx_mud_entry:\n"
    "    push edx\n"
    "    push eax\n"
    "    call dword ptr [_g_wfx_mud_orig]\n"
    "ult_wfx_after:\n"
    "    pushad\n"
    "    push dword ptr [esp + 36]\n"     // item (edx at entry)
    "    push dword ptr [esp + 36]\n"     // effect (eax at entry)
    "    call _ult_wide_fx\n"
    "    add esp, 8\n"
    "    popad\n"
    "    add esp, 8\n"
    "    ret\n"
    ".att_syntax prefix\n"
);
extern "C" void ult_wfx_sprite_entry(void), ult_wfx_mud_entry(void);

// Windows NT, supported exe, after ult_wide_apply: the effect sprite calls (8), all checked first
int ult_wide_fx_apply(void)
{
    volatile u8 *p;
    for (int i = 0; i < 7; i++) {
        p = (volatile u8 *)k_fx_sprite_sites[i];
        if (p[0] != 0xe8 || k_fx_sprite_sites[i] + 5 + *(volatile u32 *)(k_fx_sprite_sites[i] + 1) != W_FX_SPRITE) return 0;
    }
    p = (volatile u8 *)W_FX_MUD_SITE;
    if (p[0] != 0xe8 || W_FX_MUD_SITE + 5 + *(volatile u32 *)(W_FX_MUD_SITE + 1) != W_FX_MUD) return 0;
    int n = 0;
    for (int i = 0; i < 7; i++) n += patch_call(k_fx_sprite_sites[i], W_FX_SPRITE, ult_wfx_sprite_entry);
    n += patch_call(W_FX_MUD_SITE, W_FX_MUD, ult_wfx_mud_entry);
    return n;
}

#ifdef ULT_TEST
// tests/game/fx_test.py: apply the effect sprite calls once and set the view's Hor+ factor (16.16)
extern "C" int __stdcall ult_test_fx(int k16)
{
    static int applied;
    if (!applied) applied = ult_wide_fx_apply();
    g_view_k16 = k16;
    return applied;
}
#endif

// Windows NT, supported exe (from ult_compat_apply). All sites are checked before any is written.
int ult_wide_apply(void)
{
    volatile u8 *p;
    for (int i = 0; i < 8; i++) {
        p = (volatile u8 *)k_view_sites[i];
        if (p[0] != 0xe8 || k_view_sites[i] + 5 + *(volatile u32 *)(k_view_sites[i] + 1) != W_VIEWFN) goto bad;
    }
    p = (volatile u8 *)W_PROJ_MAIN;
    if (p[0] != 0xe8 || W_PROJ_MAIN + 5 + *(volatile u32 *)(W_PROJ_MAIN + 1) != W_PROJFN) goto bad;
    p = (volatile u8 *)W_PROJ_SPLIT;
    if (p[0] != 0xe8 || W_PROJ_SPLIT + 5 + *(volatile u32 *)(W_PROJ_SPLIT + 1) != W_PROJFN) goto bad;
    p = (volatile u8 *)W_CAM5_CALL;
    if (p[0] != 0xe8 || W_CAM5_CALL + 5 + *(volatile u32 *)(W_CAM5_CALL + 1) != W_CAM5FN) goto bad;
    p = (volatile u8 *)W_HZ_CALL1;
    if (p[0] != 0xe8 || W_HZ_CALL1 + 5 + *(volatile u32 *)(W_HZ_CALL1 + 1) != W_HZPROJ) goto bad;
    p = (volatile u8 *)W_HZ_CALL2;
    if (p[0] != 0xe8 || W_HZ_CALL2 + 5 + *(volatile u32 *)(W_HZ_CALL2 + 1) != W_HZPROJ) goto bad;
    {
        int n = 0;
        for (int i = 0; i < 8; i++) n += patch_call(k_view_sites[i], W_VIEWFN, ult_wview_entry);
        n += patch_call(W_PROJ_MAIN, W_PROJFN, ult_wproj_entry);
        n += patch_call(W_PROJ_SPLIT, W_PROJFN, ult_wproj_entry);
        n += patch_call(W_CAM5_CALL, W_CAM5FN, ult_wcam5_entry);
        n += patch_call(W_HZ_CALL1, W_HZPROJ, ult_whz_entry);
        n += patch_call(W_HZ_CALL2, W_HZPROJ, ult_whz_entry);
        return n;
    }
bad:
    ult_log("widescreen: view code not as expected; not applied (4:3)");
    return 0;
}
