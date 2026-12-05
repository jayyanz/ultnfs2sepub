// World detail (Release 8): measurement, debug build only, Windows NT only.
//
// Counts, per race and per minute, what the game's track block renderer and car code decide for the
// main view and the mirror: list entries, blocks not in memory, blocks beyond the draw distance, blocks
// rejected by the 45 degree edge test (and how many of those the picture actually shown would need),
// block slots in use, superblock loads, and each car's model level or why it was not drawn. Nothing
// the game does is changed: each hook calls the game's routine and only reads.
#include "../common.h"
#include "../game.h"

#if defined(ULT_DEBUG) && !defined(ULT_TEST)

#define R_TRACK      0x50f5dcu   // the track structure (slot table +0, block-to-slot map +0xc8, flags +0x320, slot records +0x450)
#define R_CAM        0x50f57cu   // the camera block being drawn (+0xa8 draw distance, 16.16)
#define R_NODES      0x50f670u   // track nodes
#define R_NCARS      0x50fc0cu   // cars
#define R_CARS       0x50f918u   // car pointers
#define R_CARREC     0x511420u   // per car, 0x20 bytes: +8 model level (-1 not drawn)
#define R_PLAYERS    0x50fad8u   // players' car pointers

#define R_BLOCKS_CALL 0x44672au  // "call 0x445d80": the block renderer, once per main and mirror view
#define R_BLOCKS_FN   0x445d80u
#define R_DIST_CALL   0x445f82u  // "call 0x447af0": a block's distance
#define R_DIST_FN     0x447af0u
#define R_LOAD_CALL   0x4470b7u  // "call 0x447500": a superblock load request
#define R_LOAD_FN     0x447500u
#define R_MARKS_CALL  0x446fc3u  // "call 0x45a2c0": a block's road marking quads (eax count, edx the list, 0x1c each)
#define R_MARKS_FN    0x45a2c0u

extern "C" {
volatile u32 g_rblocks_orig = R_BLOCKS_FN, g_rdist_orig = R_DIST_FN;
volatile u32 g_rload_orig = R_LOAD_FN, g_rmarks_orig = R_MARKS_FN;
}
extern "C" int ult_wide_view_now(void);   // wide.cpp: the view being drawn (0 main, 1 mirror)

static inline double w_sqrt(double a) { double r; __asm__("fsqrt" : "=t"(r) : "0"(a)); return r; }

// one view's counts (0 main, 1 mirror), this minute and this race
struct cnt {
    u32 frames, entries, missing, far_, edge, edge_wide, drawn, drawn_max, slots_max, loads;
    u32 c_lvl[3], c_nodes, c_far, c_behind, c_other, near_node_cull;  // cars (main view only)
    u32 c_side_a, c_side_b, ra_max, rb_max;                  // cars outside the side tests (+0x51141c, +0x511420); drawn cars' largest |axis| / depth x 100
    u32 upn_min, upn_max;                                      // units per node x 100, drawn cars
    u32 pop[5], pop_r_min, pop_r_max, pop_near;               // cars drawn one frame and not the next: by nodes, distance, behind, side, other; their |x|/z x100 (as the game made it) when the side test or other; how many within 20 units
    u32 m_wide_and[5], m_wide_sx_min, m_wide_sx_max;   // quads wholly past 45 degrees: clip codes all share bit 1, 2, 4, 8, 0x10; their screen x range (x10)
    u32 m_quads, m_wide, m_near, m_ratio, m_lists, m_lists_max, m_over10, m_overmax;   // + marking lists (blocks) a frame, max, frames over the game's 10                      // road marking quads: all, wholly past 45 degrees, with a vertex too near; largest |x|/z x100
    u32 pool_over, pool_max;                                   // frames with the render pool past its limit after the track; highest use (%)
};
static cnt g_min[2], g_race[2];
static u32 g_t0, g_frame_drawn, g_frame_lists;
static int g_view = -1;

static void add(cnt &a, const cnt &b)
{
    a.frames += b.frames; a.entries += b.entries; a.missing += b.missing; a.far_ += b.far_;
    a.edge += b.edge; a.edge_wide += b.edge_wide; a.drawn += b.drawn; a.loads += b.loads;
    if (b.drawn_max > a.drawn_max) a.drawn_max = b.drawn_max;
    if (b.slots_max > a.slots_max) a.slots_max = b.slots_max;
    for (int i = 0; i < 3; i++) a.c_lvl[i] += b.c_lvl[i];
    a.c_nodes += b.c_nodes; a.c_far += b.c_far; a.c_behind += b.c_behind; a.c_other += b.c_other;
    a.c_side_a += b.c_side_a; a.c_side_b += b.c_side_b; a.pool_over += b.pool_over;
    for (int i = 0; i < 5; i++) a.pop[i] += b.pop[i];
    a.pop_near += b.pop_near;
    if (b.pop_r_max > a.pop_r_max) a.pop_r_max = b.pop_r_max;
    if (b.pop_r_min && (!a.pop_r_min || b.pop_r_min < a.pop_r_min)) a.pop_r_min = b.pop_r_min;
    for (int i = 0; i < 5; i++) a.m_wide_and[i] += b.m_wide_and[i];
    if (b.m_wide_sx_max > a.m_wide_sx_max) a.m_wide_sx_max = b.m_wide_sx_max;
    if (b.m_wide_sx_min && (!a.m_wide_sx_min || b.m_wide_sx_min < a.m_wide_sx_min)) a.m_wide_sx_min = b.m_wide_sx_min;
    a.m_quads += b.m_quads; a.m_wide += b.m_wide; a.m_near += b.m_near;
    if (b.m_ratio > a.m_ratio) a.m_ratio = b.m_ratio;
    a.m_lists += b.m_lists; a.m_over10 += b.m_over10; a.m_overmax += b.m_overmax;
    if (b.m_lists_max > a.m_lists_max) a.m_lists_max = b.m_lists_max;
    if (b.pool_max > a.pool_max) a.pool_max = b.pool_max;
    if (b.ra_max > a.ra_max) a.ra_max = b.ra_max;
    if (b.rb_max > a.rb_max) a.rb_max = b.rb_max;
    if (b.near_node_cull && (!a.near_node_cull || b.near_node_cull < a.near_node_cull)) a.near_node_cull = b.near_node_cull;
    if (b.upn_min && (!a.upn_min || b.upn_min < a.upn_min)) a.upn_min = b.upn_min;
    if (b.upn_max > a.upn_max) a.upn_max = b.upn_max;
}

extern "C" int ult_world_setting(int what);   // world.cpp

static void report(const char *when, const cnt *c)
{
    ult_log("world %s settings now: TrackDetail %d, CarDetail %d, DrawDistance %d.%02d, MirrorDetail %d, MirrorDistance %d.%02d", when,
            ult_world_setting(0), ult_world_setting(1), ult_world_setting(2) / 100, ult_world_setting(2) % 100,
            ult_world_setting(3), ult_world_setting(4) / 100, ult_world_setting(4) % 100);
    static const char *name[2] = { "main", "mirror" };
    for (int v = 0; v < 2; v++) {
        const cnt &k = c[v];
        if (!k.frames) continue;
        u32 f = k.frames;
        ult_log("world %s %s: %lu frames; per frame list %lu, not in memory %lu, beyond distance %lu, 45 degree test %lu (%lu of them within the picture, now drawn), drawn %lu (max %lu); slots in use max %lu of 100; superblock loads %lu; render pool after the track up to %lu%%, past its limit in %lu frames",
                when, name[v], (unsigned long)f, (unsigned long)(k.entries / f), (unsigned long)(k.missing / f),
                (unsigned long)(k.far_ / f), (unsigned long)(k.edge / f), (unsigned long)(k.edge_wide / f),
                (unsigned long)(k.drawn / f), (unsigned long)k.drawn_max, (unsigned long)k.slots_max, (unsigned long)k.loads, (unsigned long)k.pool_max, (unsigned long)k.pool_over);
        ult_log("world %s %s road markings: blocks with markings %lu a frame (max %lu; over the game's 10 in %lu frames, over our 127 in %lu); %lu quads a frame, %lu a frame wholly past 45 degrees, %lu a frame with a vertex too near (clip code 0x10); largest |x|/z of a marking vertex x100 %lu",
                when, name[v], (unsigned long)(k.m_lists / f), (unsigned long)k.m_lists_max, (unsigned long)k.m_over10, (unsigned long)k.m_overmax, (unsigned long)(k.m_quads / f), (unsigned long)(k.m_wide / f), (unsigned long)(k.m_near / f), (unsigned long)k.m_ratio);
        ult_log("world %s %s road markings past 45 degrees: clip codes shared by all four corners: left %lu, right %lu, bit 4 %lu, bit 8 %lu, too near %lu (frames x quads); screen x %lu.%lu to %lu.%lu less 1000 (of 640)",
                when, name[v], (unsigned long)k.m_wide_and[0], (unsigned long)k.m_wide_and[1], (unsigned long)k.m_wide_and[2], (unsigned long)k.m_wide_and[3], (unsigned long)k.m_wide_and[4],
                (unsigned long)(k.m_wide_sx_min / 10), (unsigned long)(k.m_wide_sx_min % 10), (unsigned long)(k.m_wide_sx_max / 10), (unsigned long)(k.m_wide_sx_max % 10));
        if (v == 0)
            ult_log("world %s car pops (drawn, then not the next frame): by track nodes %lu, beyond the distance %lu, behind the camera %lu, side test %lu, other %lu; %lu of them within 20 units; |x|/z x100 of side and other pops %lu to %lu",
                    when, (unsigned long)k.pop[0], (unsigned long)k.pop[1], (unsigned long)k.pop[2], (unsigned long)k.pop[3], (unsigned long)k.pop[4],
                    (unsigned long)k.pop_near, (unsigned long)k.pop_r_min, (unsigned long)k.pop_r_max);
        if (v == 0)
            ult_log("world %s cars: model levels 0/1/2 %lu/%lu/%lu car-frames; not drawn: by track nodes (over the limit) %lu (nearest %lu units), beyond the distance %lu, behind the camera (depth under -2) %lu, by side test on +0x51141c %lu, on +0x511420 %lu, other %lu; drawn cars %lu.%02lu to %lu.%02lu units per node; drawn cars' largest axis/depth x100 (widened): +0x51141c %lu, +0x511420 %lu",
                    when, (unsigned long)k.c_lvl[0], (unsigned long)k.c_lvl[1], (unsigned long)k.c_lvl[2],
                    (unsigned long)k.c_nodes, (unsigned long)k.near_node_cull, (unsigned long)k.c_far, (unsigned long)k.c_behind,
                    (unsigned long)k.c_side_a, (unsigned long)k.c_side_b, (unsigned long)k.c_other,
                    (unsigned long)(k.upn_min / 100), (unsigned long)(k.upn_min % 100), (unsigned long)(k.upn_max / 100), (unsigned long)(k.upn_max % 100),
                    (unsigned long)k.ra_max, (unsigned long)k.rb_max);
    }
}

static int g_view_frame;   // the view's counts started (one block renderer run per view)

// a block's road marking quads, before the game draws them (camera-space x, y, z ints at +0, +4, +8 of each
// vertex, clip codes at +0x24)
extern "C" void __attribute__((used)) ult_world_marks(int n, const u8 *list)
{
    if (g_view < 0 || n <= 0 || n > 4096) return;
    cnt &c = g_min[g_view];
    g_frame_lists++;
    for (int q = 0; q < n; q++) {
        const u8 *e = list + 0x1c * q;
        int wide = 0, nearv = 0;
        for (int k = 0; k < 4; k++) {
            const u8 *v = *(u8 *const *)(e + 0xc + 4 * k);
            if (!v) continue;
            int x = *(const int *)v, z = *(const int *)(v + 8);
            if (x < 0) x = -x;
            if (z > 0x1000) {
                u32 r = (u32)((double)x * 100.0 / z);
                if (r > c.m_ratio) c.m_ratio = r;
                if (x > z) wide++;
            }
            if (v[0x24] & 0x10) nearv = 1;
        }
        c.m_quads++;
        if (wide == 4) {
            c.m_wide++;
            u8 andc = 0xff;
            for (int k = 0; k < 4; k++) {
                const u8 *v = *(u8 *const *)(e + 0xc + 4 * k);
                if (!v) { andc = 0; break; }
                andc &= v[0x24];
                float sx = *(const float *)(v + 0x10);
                if (sx > -10000.0f && sx < 10000.0f) {
                    u32 t = (u32)((sx + 1000.0f) * 10.0f);   // +1000 so negatives fit
                    if (!c.m_wide_sx_min || t < c.m_wide_sx_min) c.m_wide_sx_min = t;
                    if (t > c.m_wide_sx_max) c.m_wide_sx_max = t;
                }
            }
            static const u8 bits[5] = { 1, 2, 4, 8, 0x10 };
            for (int b = 0; b < 5; b++) if (andc & bits[b]) c.m_wide_and[b]++;
        }
        if (nearv) c.m_near++;
    }
}

// before the block renderer: the camera block's list (edx) and the slots
extern "C" void __attribute__((used)) ult_world_blocks_pre(const short *list)
{
    g_view = ult_wide_view_now();
    if (g_view != 0 && g_view != 1) { g_view = -1; return; }
    u32 tr = GAME_U32(R_TRACK);
    if (!tr) { g_view = -1; return; }
    cnt &c = g_min[g_view];
    c.frames++;
    g_frame_drawn = 0;
    g_frame_lists = 0;
    for (int i = 0; i < 100; i++) {
        int e = list[i];
        if (e < 0 || e >= 300) continue;
        c.entries++;
        if (*(volatile short *)(tr + 0xc8 + 2 * e) < 0) c.missing++;
    }
    u32 used = 0;
    for (int i = 0; i < 100; i++) if (*(volatile short *)(tr + 2 * i) >= 0) used++;
    if (used > c.slots_max) c.slots_max = used;
    g_view_frame = 1;
}

extern "C" void __attribute__((used)) ult_world_blocks_post(void)
{
    if (g_view < 0) return;
    cnt &c = g_min[g_view];
    c.drawn += g_frame_drawn;
    if (g_frame_drawn > c.drawn_max) c.drawn_max = g_frame_drawn;
    c.m_lists += g_frame_lists;
    if (g_frame_lists > c.m_lists_max) c.m_lists_max = g_frame_lists;
    if (g_frame_lists > 10) c.m_over10++;
    if (g_frame_lists > 127) c.m_overmax++;   // more than our table holds (E_MARKS_MAX, world.cpp): some dropped
    {   // the render pool after this view's track blocks and markings (the game leaves the rest out past the limit)
        u32 base = GAME_U32(0x5200a4u), next = GAME_U32(0x5200a8u), lim = GAME_U32(0x520094u);
        if (base && lim && next >= base) {
            u32 pc = (u32)((unsigned long long)(next - base) * 100u / lim);
            if (pc > c.pool_max) c.pool_max = pc;
            if (next - base > lim) c.pool_over++;
        }
    }
    g_view = -1;
    u32 now = GetTickCount();
    if (!g_t0) g_t0 = now;
    if (now - g_t0 >= 60000) {
        report("minute", g_min);
        add(g_race[0], g_min[0]); add(g_race[1], g_min[1]);
        ult_memset(g_min, 0, sizeof g_min);
        g_t0 = now;
    }
}

// a block's squared distance (the game's units) against the camera's draw distance
extern "C" void __attribute__((used)) ult_world_dist(int d)
{
    if (g_view < 0) return;
    u32 cam = GAME_U32(R_CAM);
    if (!cam) return;
    int lim = *(volatile int *)(cam + 0xa8) >> 12;
    lim = (lim * lim) >> 6;
    if (d > lim) g_min[g_view].far_++;
}

// a block's four corners in camera space (0x30 bytes apart; x at +0, z at +8), as the game made them,
// from world.cpp before it widens them: the game's own 45 degree test, the same test against the
// picture's real width (e16, 16.16), and whether the block is now drawn
extern "C" void ult_world_edge(const int *p, int e16)
{
    if (g_view < 0) return;
    double e = e16 > 0 && e16 < 0x10000 ? (double)e16 / 65536.0 : 1.0;
    int r = 1, l = 1, rw = 1, lw = 1;
    for (int i = 0; i < 4; i++) {
        const int *q = p + 12 * i;
        if (!(q[0] > q[2])) r = 0;
        if (!(-q[0] > q[2])) l = 0;
        double x = (double)q[0] * e, z = (double)q[2];
        if (!(x > z)) rw = 0;
        if (!(-x > z)) lw = 0;
    }
    cnt &c = g_min[g_view];
    if (r || l) { c.edge++; if (!(rw || lw)) c.edge_wide++; }
    if (!(rw || lw)) g_frame_drawn++;
}

extern "C" void __attribute__((used)) ult_world_load(void)
{
    g_min[0].loads++;   // streaming is shared by the views; counted with the main view
}

static int node_dist(int a, int b)
{
    int n = GAME_I32(R_NODES);
    if (a > b) { int t = a; a = b; b = t; }
    int d = b - a, w = a + n - b;
    return d < w ? d : w;
}

extern "C" volatile int g_view_e16;   // wide.cpp
static int g_was_drawn[16];           // each car drawn in the last main view frame
static int g_pop_lines;
extern "C" volatile u32 g_wcars_view;  // world.cpp               // pop lines logged this race

// after the cars' levels for a view (main view, one player only), from world.cpp
extern "C" void ult_world_cars(void)
{
    if (ult_wide_view_now() != 0 || GAME_I32(G_SPLIT) == 1) return;
    int n = GAME_I32(R_NCARS);
    u32 me = GAME_U32(R_PLAYERS + 4 * GAME_I32(G_SLOT));
    if (!me || n <= 0 || n > 16) return;
    cnt &c = g_min[0];
    for (int i = 0; i < n; i++) {
        u32 car = GAME_U32(R_CARS + 4 * i);
        if (!car || car == me) continue;
        int lvl = GAME_I32(R_CARREC + 0x20 * i + 8);
        double dx = (double)(GAME_I32(car + 0x9c) - GAME_I32(me + 0x9c)) / 65536.0;
        double dy = (double)(GAME_I32(car + 0xa0) - GAME_I32(me + 0xa0)) / 65536.0;
        double dz = (double)(GAME_I32(car + 0xa4) - GAME_I32(me + 0xa4)) / 65536.0;
        double dist = w_sqrt(dx * dx + dy * dy + dz * dz);
        int nd = node_dist(GAME_I32(car + 0x14), GAME_I32(me + 0x14));
        int za = GAME_I32(R_CARREC + 0x20 * i + 4), aa = GAME_I32(R_CARREC + 0x20 * i - 4), bb = GAME_I32(R_CARREC + 0x20 * i);
        if (aa < 0) aa = -aa;
        if (bb < 0) bb = -bb;
        if (lvl >= 0 && lvl <= 2) {
            c.c_lvl[lvl]++;
            if (za > 0x10000) {
                u32 ra = (u32)((double)aa * 100.0 / za), rb = (u32)((double)bb * 100.0 / za);
                if (ra > c.ra_max) c.ra_max = ra;
                if (rb > c.rb_max) c.rb_max = rb;
            }
            if (nd > 10) {
                u32 upn = (u32)(dist * 100.0 / nd);
                if (!c.upn_min || upn < c.upn_min) c.upn_min = upn;
                if (upn > c.upn_max) c.upn_max = upn;
            }
        } else if (lvl < 0 && GAME_U8(car + 0x8d)) {
            int lim = GAME_U8(0x46ae9c), far_ = GAME_I32(0x46ad1c);     // the game's limits as now patched
            int approx = GAME_I32(R_CARREC + 0x20 * i - 8);
            int why;
            if (nd > lim) {
                c.c_nodes++; why = 0;
                u32 d = (u32)(dist + 0.5);
                if (!c.near_node_cull || d < c.near_node_cull) c.near_node_cull = d;
            } else if (approx > far_ || za > far_) { c.c_far++; why = 1; }
            else if (za < -0x20000) { c.c_behind++; why = 2; }
            else if (aa / 2 > za) { c.c_side_a++; why = 3; }
            else if (bb / 2 > za) { c.c_side_b++; why = 3; }
            else { c.c_other++; why = 4; }
            if (g_was_drawn[i]) {
                if (g_pop_lines < 60) {   // each pop's values, the first 60 a race: which test, and what it saw
                    static const char *wn[5] = { "track nodes", "distance", "behind (+0x511424 under -2)", "side", "other" };
                    g_pop_lines++;
                    u32 cam = g_wcars_view;   // the view the cars were culled for (world.cpp)
                    ult_log("world car pop: car %d %s; +0x511424 %d, +0x51141c %d (widened), +0x511420 %d (widened), approx %d (16.16), "
                            "nodes %d, %d.%01d units away; view +8 %d %d %d, rows +0x2c %d %d %d, +0x38 %d %d %d, +0x44 %d %d %d, +0x50 %d %d %d",
                            i, wn[why], za, GAME_I32(R_CARREC + 0x20 * i - 4), GAME_I32(R_CARREC + 0x20 * i), approx, nd,
                            (int)dist, (int)(dist * 10) % 10,
                            cam ? GAME_I32(cam + 8) : 0, cam ? GAME_I32(cam + 0xc) : 0, cam ? GAME_I32(cam + 0x10) : 0,
                            cam ? GAME_I32(cam + 0x2c) : 0, cam ? GAME_I32(cam + 0x30) : 0, cam ? GAME_I32(cam + 0x34) : 0,
                            cam ? GAME_I32(cam + 0x38) : 0, cam ? GAME_I32(cam + 0x3c) : 0, cam ? GAME_I32(cam + 0x40) : 0,
                            cam ? GAME_I32(cam + 0x44) : 0, cam ? GAME_I32(cam + 0x48) : 0, cam ? GAME_I32(cam + 0x4c) : 0,
                            cam ? GAME_I32(cam + 0x50) : 0, cam ? GAME_I32(cam + 0x54) : 0, cam ? GAME_I32(cam + 0x58) : 0);
                }
                c.pop[why]++;
                if (dist < 20.0) c.pop_near++;
                if (why >= 3 && za > 0x1000) {
                    int e16 = g_view_e16 > 0 && g_view_e16 < 0x10000 ? g_view_e16 : 0x10000;
                    u32 r = (u32)((double)aa * 65536.0 / e16 * 100.0 / za);
                    if (r > c.pop_r_max) c.pop_r_max = r;
                    if (!c.pop_r_min || r < c.pop_r_min) c.pop_r_min = r;
                }
            }
        }
        g_was_drawn[i] = lvl >= 0 && lvl <= 2;
    }
}

// race end: the race's totals, with the minute not yet reported
void ult_world_race_end(void)
{
    add(g_race[0], g_min[0]); add(g_race[1], g_min[1]);
    report("race", g_race);
    ult_memset(g_min, 0, sizeof g_min);
    ult_memset(g_race, 0, sizeof g_race);
    ult_memset(g_was_drawn, 0, sizeof g_was_drawn);
    g_pop_lines = 0;
    g_t0 = 0;
}

__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_rblocks_entry\n"
    "_ult_rblocks_entry:\n"
    "    pushad\n"
    "    push edx\n"
    "    call _ult_world_blocks_pre\n"
    "    add esp, 4\n"
    "    popad\n"
    "    call dword ptr [_g_rblocks_orig]\n"
    "    pushad\n"
    "    call _ult_world_blocks_post\n"
    "    popad\n"
    "    ret\n"
    ".globl _ult_rdist_entry\n"
    "_ult_rdist_entry:\n"
    "    call dword ptr [_g_rdist_orig]\n"
    "    pushad\n"
    "    push eax\n"
    "    call _ult_world_dist\n"
    "    add esp, 4\n"
    "    popad\n"
    "    ret\n"
    ".globl _ult_rload_entry\n"
    "_ult_rload_entry:\n"
    "    pushad\n"
    "    call _ult_world_load\n"
    "    popad\n"
    "    jmp dword ptr [_g_rload_orig]\n"
    ".globl _ult_rmarks_entry\n"
    "_ult_rmarks_entry:\n"
    "    pushad\n"
    "    push edx\n"
    "    push eax\n"
    "    call _ult_world_marks\n"
    "    add esp, 8\n"
    "    popad\n"
    "    jmp dword ptr [_g_rmarks_orig]\n"
    ".att_syntax\n");
extern "C" void ult_rblocks_entry(void), ult_rdist_entry(void), ult_rload_entry(void), ult_rmarks_entry(void);

static int call_is(u32 va, u32 target)
{
    volatile u8 *p = (volatile u8 *)va;
    return p[0] == 0xe8 && va + 5 + *(volatile u32 *)(va + 1) == target;
}

static void set_call(u32 va, void (*fn)(void))
{
    DWORD old;
    if (!VirtualProtect((void *)va, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    *(volatile u32 *)(va + 1) = (u32)fn - (va + 5);
    VirtualProtect((void *)va, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, 5);
}

// Windows NT, supported exe (from ult_compat_apply). All sites are checked before any is written.
int ult_world_measure_apply(void)
{
    static const u32 site[4] = { R_BLOCKS_CALL, R_DIST_CALL, R_LOAD_CALL, R_MARKS_CALL };
    static const u32 fn[4] = { R_BLOCKS_FN, R_DIST_FN, R_LOAD_FN, R_MARKS_FN };
    static void (*const entry[4])(void) = { ult_rblocks_entry, ult_rdist_entry, ult_rload_entry, ult_rmarks_entry };
    for (int i = 0; i < 4; i++)
        if (!call_is(site[i], fn[i])) { ult_log("world: track and car code not as expected; not measured"); return 0; }
    for (int i = 0; i < 4; i++) set_call(site[i], entry[i]);
    ult_log("world: measuring track blocks, road markings, slots and cars (debug)");
    return 4;
}

#endif
