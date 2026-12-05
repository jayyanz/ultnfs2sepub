// World detail (Release 8), Windows NT only: applied with the other Windows 11 patches (compat.cpp),
// never on Windows 9x, so real 3dfx Glide is unchanged.
//
// Edge culling at wide views. Before it draws a track block, the game turns the block's four corners
// into camera space and leaves the block out if all four lie more than 45 degrees to one side
// (x > z). That fixed wedge was right for its 90 degree, 4:3 picture; with Hor+ the picture is wider
// (139 degrees at 32:9), so whole blocks at the sides went missing, worst into hairpins. The cars have
// a wider wedge of their own (twice the depth, 63 degrees). Both now see the picture actually shown:
// the corners' and the cars' sideways distance is multiplied by the view's width factor (the Hor+
// factor times the field of view factor, from wide.cpp) before the game's own test. The values are used
// for nothing but those tests. At 4:3 the factor is 1 and nothing changes. The car test compares two
// camera-space axes with the depth, and which one is across the screen is not certain from the code, so both
// are widened (the other then only lets through cars just above or below the picture, which clipping removes).
//
// TrackDetail=1: every track block at its high detail (the road markings, extra block 9 items, are drawn for
// high detail blocks only).
//
// Objects at the edges: the routine that puts a car into the frame's render list (0x46f550, called at 0x46b71e
// with the car's centre in camera space) leaves it out when that point is more than 45 degrees to the side
// (|x| > z), unless the cars' culling marked it near (within 10 units ahead and 30 to the right only). So AI cars
// beside and ahead at a wide picture vanished, most on the left. The
// same 45 degree test is in its twin 0x46f670 (called at 0x43215d, a single point object). Both calls now go
// through our test with x times the view's width factor (as the block corners), with the game's semantics: out
// only if every point is past the line. At 4:3 the factor is 1 and the game's routine runs unchanged.
//
// Lists into the render list: 0x46f780 (the road markings' flush 0x45a2b6, track lists at 0x446657..0x44669a,
// 0x47d807) puts each polygon of a list into the frame's depth buckets and, when its last argument is set, leaves
// out a polygon whose four corners are all past 45 degrees. That cut the road markings off at the old picture's
// edge. At a wide view the routine is ours (same buckets, same order, x times the width factor in
// the test); at 4:3 the game's runs.
//
// Road markings: each track block drawn at high detail hands its road marking quads to 0x45a2c0, which links
// them into one list per block and keeps the lists in a table of ten (0x510814, 8 bytes each: first and last);
// 0x45a280 puts them into the frame's render list after the track. The eleventh block's markings onwards were
// built and then dropped ("cmp esi, 0xa; jge" at 0x45a4a9). Ten was enough for the game's 90 degree view at its
// own detail; with the wider picture (more blocks pass the widened edge test) and TrackDetail it is not: the
// markings went missing on the blocks drawn last, those at the sides (measured: 16 blocks a frame, 23 at most).
// The table now has room for 127 lists (all four uses point at ours) and the limit is 127, the most the
// game's one-byte signed compare can hold. 64 was not enough with TrackDetail and DrawDistance 2.0:
// North Country at 32:9 reached 72 blocks with markings in a frame, so the
// furthest blocks' markings and signs came and went. On by default with the edge test fix; at the game's own
// settings ten are rarely reached, so nothing else changes.
//
// DrawDistance (1.0 to 2.0, one player): the game draws only the blocks named in the camera block's neighbour
// list (from the track file, reaching 500 units at most), within the camera's distance (+0xa8: 500 by day, 200 at
// night through the view distance step), marks the first +0xb8 (24) of them wanted for streaming, and stops
// adding blocks once +0xb4 (700) polygons are drawn (0x444fb0, with hysteresis). For the one-player main view
// with a setting above 1.0, the block renderer (called at 0x44672a) is given the camera block's list with the
// blocks along the track out to 1,000 units appended (EA's list first, unchanged; then the next and previous
// blocks in turn, those within 1,048 units of the block's centre and not already listed; at most 100 entries),
// and for that call the distance is multiplied by the setting (so night gets 0.4 times it), the polygon budget
// by its square and the wanted count covers the whole list. Everything is put back after the call; the mirror,
// split screen and 1.0 keep the game's list and values. The AI cars' limits (50 track nodes, 200 units ahead)
// are multiplied by the setting too, one player only (0x46ae9c, 0x46ad1c; split screen keeps its own).
//
// Render pool: the game builds each frame's render list in one block of 700 KB (0xaf000, allocated at race
// set-up by 0x42ed80, limit 100 bytes short of it). When a frame needs more, the track blocks and road markings
// still to come are left out (0x46e370 checks the limit) while some routines write on past it unchecked.
// At 32:9 with TrackDetail, CarDetail and the AI car limits doubled a race reached 101%. The block is
// now four times the size (2.8 MB), taken once from Windows: the game's own memory manager has a fixed arena and
// cannot give 2.8 MB (asking it to crashed at the first frame on the null block). The race set-up's
// allocation (0x46e3e6) gets our block and its size as the limit; the race end's free (0x46db68) leaves it alone.
// If Windows refuses, the game's own 700 KB is used. Windows NT only, like the rest.
//
// Mirror (MirrorDetail, MirrorDistance). The game draws the rear-view mirror with its own
// camera block (100 units, 250 polygons, 6 blocks wanted) and always at the lowest track detail (0x447b80 returns
// 0 for view type 1), and its cars within 150 units (0x46ad9c). MirrorDetail=1 has the mirror's blocks choose
// their detail as the main view's do (the game's rule with the mirror camera's own 40 and 80 unit bands, or high
// everywhere with TrackDetail=1). MirrorDistance multiplies the mirror's 100 units (and its car distance and
// polygon budget), but never beyond the main view's distance at that moment (so at night 0.4 times it, and never
// past what the main view keeps in memory); past EA's 500 unit lists the same longer list as the main view's is
// used. The mirror's wanted count is left alone, so the mirror never asks for blocks to be loaded: it draws only
// blocks the main view already keeps. Split screen and the defaults (0 and 1.0) keep the game's mirror.
#include "common.h"
#include "game.h"

#define E_CORNERS_CALL 0x445fdbu   // "call 0x47e9b0": a block's four corners to camera space, for the edge test
#define E_CORNERS_FN   0x47e9b0u
#define E_CARX_SITE    0x46afa3u   // "mov [ebx + 0x51141c], eax": a car's camera-space x, for its edge test
#define E_CARY_SITE    0x46afe7u   // "mov [ebx + 0x511420], eax": the car's other camera-space axis (see below)
#define E_OBJ1_CALL       0x46b71eu   // "call 0x46f550": a car into the render list (4 points: eax, edx, ebx, ecx; 4 stack args, the 4th the test flag)
#define E_OBJ1_FN         0x46f550u
#define E_OBJ1_AFTER      0x46f5aeu   // past its 45 degree test
#define E_OBJ2_CALL       0x43215du   // "call 0x46f670": an object into the render list (4 points; 2 stack args; always tested)
#define E_OBJ2_FN         0x46f670u
#define E_OBJ2_AFTER      0x46f6ccu
#define E_LIST_FN         0x46f780u   // a polygon list into the render list: stack list, (unused), depth, test flag; ret 0x10
#define E_LIST_BUCKETS    0x53ecccu   // the depth buckets' heads (int *), and tails at 0x53ecd0
#define E_BLOCKS_CALL     0x44672au   // "call 0x445d80": the block renderer (eax the view, edx the camera block's list)
#define E_BLOCKS_FN       0x445d80u
#define E_CAM             0x50f57cu   // the camera block being drawn: +0x8c its block's slot, +0xa8 distance, +0xb4 polygon budget, +0xb8 wanted count
#define E_TRACK           0x50f5dcu   // the track structure: slot table (words) at +0, slot records from +0x450 (list at +0x4c)
#define E_LASTBLOCK       0x50f5d8u   // the last block's number
#define E_CENTRES         0x4d74a4u   // the blocks' centres: 3 ints (16.16) each
#define E_CAR_NODES       0x46ae9cu   // "cmp eax, 0x32": the cars' track node limit (imm8)
#define E_CAR_DIST        0x46ad1cu   // "mov eax, 0xc80000": the cars' distance limit, one player (16.16)
#define E_CAR_MDIST       0x46ad9cu   // "mov edi, 0x960000": the cars' distance limit in the mirror (16.16)
#define E_VIEWSTEP        0x50f570u   // the view distance step (0 far, 1, 2 nearest; night 2)
#define E_STEPFACTOR      0x4d3a60u   // its factors (16.16): 1.0, 0.55, 0.4
#define E_MARKS_CMP       0x45a4abu   // "cmp esi, 0xa": the road marking lists kept per frame (imm8)
#define E_MARKS_USE1      0x45a2a3u   // "mov ecx, [edx*8 + 0x510818]" (disp32): a list's last quad, when flushed
#define E_MARKS_USE2      0x45a2abu   // "mov ebx, [edx*8 + 0x510814]": its first
#define E_MARKS_USE3      0x45a4b7u   // "mov [esi*8 + 0x510814], ecx": stored
#define E_MARKS_USE4      0x45a4c4u   // "mov [esi*8 + 0x510818], ecx"
#define E_MARKS_TABLE     0x510814u
#define E_MARKS_MAX       127   // the most the game's signed imm8 compare takes
#define E_POOL_ALLOC_CALL 0x46e3e6u   // "call 0x42ed80": the render pool (eax: where its size goes; returns the block)
#define E_POOL_ALLOC_FN   0x42ed80u
#define E_POOL_FREE_CALL  0x46db68u   // "call 0x42ed70": the render pool freed (eax: the block)
#define E_POOL_FREE_FN    0x42ed70u
#define E_POOL_NEW        (4u * 0xaf000u)
#define E_LOD_FN       0x447b80u   // a track block's level of detail: eax the view (+0: 1 the mirror), edx its distance; 0 low, 1 medium, 2 high
#define E_LOD_CALL1    0x44605bu
#define E_LOD_CALL2    0x4460beu
#define E_CARS_FN      0x46ad10u   // the cars' model levels and culling for a view
#define E_CARS_CALL    0x46ac2cu
#define E_NCARS        0x50fc0cu   // cars
#define E_CARREC       0x511420u   // per car, 0x20 bytes: +8 model level (0 full, 1, 2 lowest; -1 not drawn)

extern "C" {
volatile u32 g_wedge_orig = E_CORNERS_FN, g_wedge_ret, g_wedge_buf;
volatile u32 g_wlod_orig = E_LOD_FN, g_wcars_orig = E_CARS_FN, g_wlod_view, g_wcars_view;
volatile u32 g_marks_table[2 * E_MARKS_MAX];
volatile u32 g_obj1_orig = E_OBJ1_FN, g_obj1_after = E_OBJ1_AFTER, g_obj2_orig = E_OBJ2_FN, g_obj2_after = E_OBJ2_AFTER;
volatile int g_obj_vis;
volatile u32 g_wblocks_orig = E_BLOCKS_FN, g_wblocks_list;
volatile u32 g_list_cont = E_LIST_FN + 5;   // per list: first, last
volatile u32 g_pool_buf, g_pool_alloc_orig = E_POOL_ALLOC_FN, g_pool_free_orig = E_POOL_FREE_FN;
volatile int g_track_hi;           // TrackDetail=1: high detail at every distance (not the mirror)
volatile int g_mirror_lod;         // MirrorDetail=1: the mirror's blocks choose their detail as the main view's
volatile int g_lod_main_view;      // a view word of 0 (the main view), for asking the game's rule for the mirror
extern volatile int g_view_e16;    // wide.cpp: the view's width factor against 90 degrees (16.16; 0x10000 at 4:3)
}

#if defined(ULT_DEBUG) && !defined(ULT_TEST)
extern "C" void ult_world_edge(const int *p, int e16);   // debug/worldmeasure.cpp
extern "C" void ult_world_cars(void);
#endif

// The settings, from nfs2glide.dll (nfs2glide.ini; the debug build's keys switch them live):
// 0 TrackDetail, 1 CarDetail, 2 DrawDistance (hundredths), 3 MirrorDetail, 4 MirrorDistance (hundredths).
// 0 without nfs2glide.dll.
typedef int (__cdecl *world_fn)(int);
static world_fn g_wset;
static int g_wset_looked;
#ifdef ULT_TEST
static int g_test_force;           // emulator tests: bit 0 TrackDetail, bit 1 CarDetail, bit 2 MirrorDetail,
#endif                             // bits 8..15 DrawDistance, 16..31 MirrorDistance (hundredths)
static int wset(int what)
{
#ifdef ULT_TEST
    if (what == 2) return (g_test_force >> 8) & 0xff;   // DrawDistance in hundredths
    if (what == 4) return (g_test_force >> 16) & 0xffff;
    if (what == 3) return (g_test_force >> 2) & 1;
    return (g_test_force >> what) & 1;
#endif
    if (!g_wset && g_wset_looked < 1000) {   // looked up again until nfs2glide.dll is loaded (not yet when the patches go in)
        g_wset_looked++;
        HMODULE h = GetModuleHandleA("nfs2glide.dll");
        if (h) g_wset = (world_fn)GetProcAddress(h, "nfs2glide_world");
    }
    return g_wset ? g_wset(what) : 0;
}

static int write_code(u32 va, const u8 *b, int n);

extern "C" int ult_world_setting(int what) { return wset(what); }   // for the debug log

// the four corners (0x30 bytes apart; x at +0, z at +8), straight after the game made them
extern "C" void __attribute__((used)) ult_world_corners(int *p)
{
    int e = g_view_e16;
    g_track_hi = wset(0);              // read here, before the block's level of detail is chosen
    g_mirror_lod = wset(3);
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
    ult_world_edge(p, e);
#endif
    if (e <= 0 || e >= 0x10000) return;
    for (int i = 0; i < 4; i++) p[12 * i] = (int)(((long long)p[12 * i] * e) >> 16);
}

// after the cars' model levels for a view: CarDetail=1 gives every drawn car its full model
extern "C" void __attribute__((used)) ult_world_cars_after(void)
{
    if (wset(1)) {
        int n = GAME_I32(E_NCARS);
        if (n > 0 && n <= 16)
            for (int i = 0; i < n; i++) {
                volatile int *lvl = (volatile int *)(E_CARREC + 0x20 * i + 8);
                if (*lvl == 1 || *lvl == 2) *lvl = 0;
            }
    }
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
    ult_world_cars();
#endif
}

// ---- DrawDistance ----
static int dd_setting(void)
{
    int d = wset(2);
    return d < 100 ? 100 : d > 200 ? 200 : d;
}

static u32 g_dd_track, g_dd_centres;
static int g_dd_nblocks;
static short g_dd_extra[300][72];    // per block: the blocks along the track to append (-1 ends), built when first needed
static unsigned char g_dd_built[300];
static short g_dd_list[100];         // the list handed to the block renderer this call
static int g_dd_saved, g_dd_a8, g_dd_b4, g_dd_b8;
static u32 g_dd_cam;

// the main view's draw distance now, in units (500 by day times the view distance step's factor, times
// DrawDistance in one player)
static int main_units(void)
{
    int step = GAME_I32(E_VIEWSTEP);
    if (step < 0 || step > 2) step = 0;
    int f = GAME_I32(E_STEPFACTOR + 4 * step);
    if (f <= 0 || f > 0x10000) f = 0x10000;
    int dd = GAME_I32(G_SPLIT) == 1 ? 100 : dd_setting();
    return (int)(((long long)500 * f * dd + (50LL << 16)) / (100LL << 16));   // rounded: 0.4 is 0x6666
}

// MirrorDistance now, in hundredths of the game's 100 units (so in units), capped at the main view's distance
static int mirror_setting(void)
{
    int m = wset(4);
    if (m < 100) m = 100;
    if (m > 1000) m = 1000;
    int cap = main_units();
    if (m > cap) m = cap < 100 ? 100 : cap;
    return m;
}

static void dd_build(int b)
{
    const int *c = (const int *)GAME_U32(E_CENTRES);
    double cx = c[3 * b] / 65536.0, cz = c[3 * b + 2] / 65536.0, lim = 1048.0 * 1048.0;
    int n = 0, N = g_dd_nblocks;
    for (int k = 1; k <= 63 && n < 71; k++)
        for (int side = 0; side < 2 && n < 71; side++) {
            int o = side ? (b - k) % N : (b + k) % N;
            if (o < 0) o += N;
            if (o == b) continue;
            double dx = c[3 * o] / 65536.0 - cx, dz = c[3 * o + 2] / 65536.0 - cz;
            if (dx * dx + dz * dz <= lim) g_dd_extra[b][n++] = (short)o;
        }
    g_dd_extra[b][n] = -1;
    g_dd_built[b] = 1;
}

// before the block renderer: the list to draw from (the game's, or ours with the blocks further along)
extern "C" void __attribute__((used)) ult_world_dd_pre(const int *view, short *list)
{
    g_wblocks_list = (u32)list;
    g_dd_saved = 0;
    if (!view || GAME_I32(G_SPLIT) == 1) return;
    int mirror = *view == 1;
    int dd = mirror ? mirror_setting() : dd_setting();
    if (dd <= 100) return;
    u32 tr = GAME_U32(E_TRACK), cam = GAME_U32(E_CAM), cen = GAME_U32(E_CENTRES);
    int nb = GAME_I32(E_LASTBLOCK) + 1;
    if (!tr || !cam || !cen || nb < 2 || nb > 300) return;
    if (tr != g_dd_track || cen != g_dd_centres || nb != g_dd_nblocks) {
        g_dd_track = tr; g_dd_centres = cen; g_dd_nblocks = nb;
        for (int i = 0; i < 300; i++) g_dd_built[i] = 0;
    }
    int slot = GAME_I32(cam + 0x8c);
    if (slot < 0 || slot >= 100) return;
    int blk = *(volatile short *)(tr + 2 * slot);
    if (blk < 0 || blk >= nb) return;
    if (!g_dd_built[blk]) dd_build(blk);
    int len = 0;
    for (int i = 0; i < 100; i++) { g_dd_list[i] = list[i]; if (list[i] != -1) len = i + 1; }
    for (int j = 0; g_dd_extra[blk][j] != -1 && len < 100; j++) {
        short o = g_dd_extra[blk][j];
        int dup = 0;
        for (int i = 0; i < len && !dup; i++) dup = g_dd_list[i] == o;
        if (!dup) g_dd_list[len++] = o;
    }
    g_dd_cam = cam;
    g_dd_a8 = GAME_I32(cam + 0xa8); g_dd_b4 = GAME_I32(cam + 0xb4); g_dd_b8 = GAME_I32(cam + 0xb8);
    g_dd_saved = 1;
    GAME_I32(cam + 0xa8) = (int)((long long)g_dd_a8 * dd / 100);
    GAME_I32(cam + 0xb4) = (int)((long long)g_dd_b4 * dd * dd / 10000);
    if (len > g_dd_b8 && !mirror) GAME_I32(cam + 0xb8) = len;   // the mirror never asks for blocks to be loaded
    g_wblocks_list = (u32)g_dd_list;
}

extern "C" void __attribute__((used)) ult_world_dd_post(void)
{
    if (!g_dd_saved) return;
    GAME_I32(g_dd_cam + 0xa8) = g_dd_a8; GAME_I32(g_dd_cam + 0xb4) = g_dd_b4; GAME_I32(g_dd_cam + 0xb8) = g_dd_b8;
    g_dd_saved = 0;
}

// before the cars' culling for a view: their limits times the setting, one player only
static int g_car_ok, g_car_nodes = 0x32, g_car_dist = 0xc80000, g_car_mdist = 0x960000;
extern "C" void __attribute__((used)) ult_world_cars_before(void)
{
    if (!g_car_ok) return;
    int dd = GAME_I32(G_SPLIT) == 1 ? 100 : dd_setting();
    int nodes = 50 * dd / 100, dist = (int)((long long)0xc80000 * dd / 100);
    if (nodes != g_car_nodes) { u8 b = (u8)nodes; if (write_code(E_CAR_NODES, &b, 1)) g_car_nodes = nodes; }
    if (dist != g_car_dist) { u8 b[4]; *(u32 *)b = (u32)dist; if (write_code(E_CAR_DIST, b, 4)) g_car_dist = dist; }
    // the mirror's cars: the game's 150 units times MirrorDistance, never past the main view's distance (nor under 150)
    int md = GAME_I32(G_SPLIT) == 1 ? 100 : mirror_setting(), mu = 150 * md / 100, cap = main_units();
    if (mu > cap) mu = cap;
    if (mu < 150) mu = 150;
    int mdist = mu << 16;
    if (mdist != g_car_mdist) { u8 b[4]; *(u32 *)b = (u32)mdist; if (write_code(E_CAR_MDIST, b, 4)) g_car_mdist = mdist; }
}

// the game's object test widened: 0 when every point (x at +0, z at +8) is past the 45 degree line once x is
// multiplied by the view's width factor
extern "C" void __attribute__((used)) ult_world_obj(const int *a, const int *b, const int *c, const int *d)
{
    int e = g_view_e16;
    if (e <= 0 || e > 0x10000) e = 0x10000;
    const int *p[4] = { a, b, c, d };
    int vis = 0;
    for (int i = 0; i < 4 && !vis; i++) {
        long long x = ((long long)p[i][0] * e) >> 16;
        if (x < 0) x = -x;
        if (x <= p[i][2]) vis = 1;
    }
    g_obj_vis = vis;
}

// 0x46f780 at a wide view: each polygon (corner pointers at +0xc..+0x18; x at +0, z at +8, a shift at +0xc of
// each corner) into its depth bucket, first in the list first in, as the game does
extern "C" void __attribute__((used)) ult_world_list(u32 node, int depth, int test)
{
    int e = g_view_e16;
    depth -= 0xa0000;
    u32 *heads = *(u32 *volatile *)E_LIST_BUCKETS, *tails = *(u32 *volatile *)(E_LIST_BUCKETS + 4);
    while (node) {
        u32 next = *(volatile u32 *)node;
        const int *c[4];
        for (int k = 0; k < 4; k++) c[k] = *(const int *const *)(node + 0xc + 4 * k);
        int out = 0;
        if (test) {
            out = 1;
            for (int k = 0; k < 4 && out; k++) {
                long long x = ((long long)c[k][0] * e) >> 16;
                if (x < 0) x = -x;
                if (x <= c[k][2]) out = 0;
            }
        }
        if (!out) {
            u32 sum = 0;
            for (int k = 0; k < 4; k++) sum += (u32)c[k][2] << (((const short *)c[k])[6] & 31);
            int b = (int)(((int)sum >> 2) - depth) >> 15;
            if (b >= 0 && b <= 0x4d7) {
                u32 head = heads[b];
                *(volatile u32 *)node = head;
                heads[b] = node;
                if (!head) tails[b] = node;
            }
        }
        node = next;
    }
}

__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_wedge_entry\n"
    "_ult_wedge_entry:\n"                       // called as the game's 0x47e9b0: registers, one stack argument (the corners)
    "    pop dword ptr [_g_wedge_ret]\n"
    "    push eax\n"
    "    mov eax, dword ptr [esp + 4]\n"
    "    mov dword ptr [_g_wedge_buf], eax\n"
    "    pop eax\n"
    "    call dword ptr [_g_wedge_orig]\n"       // ret 4 takes the argument
    "    pushad\n"
    "    push dword ptr [_g_wedge_buf]\n"
    "    call _ult_world_corners\n"
    "    add esp, 4\n"
    "    popad\n"
    "    jmp dword ptr [_g_wedge_ret]\n"
    ".globl _ult_wcarx_entry\n"
    "_ult_wcarx_entry:\n"                       // replaces "mov [ebx + 0x51141c], eax" (eax is reloaded straight after)
    "    push edx\n"
    "    imul dword ptr [_g_view_e16]\n"
    "    shrd eax, edx, 16\n"
    "    pop edx\n"
    "    mov dword ptr [ebx + 0x51141c], eax\n"
    "    ret\n"
    ".globl _ult_wcary_entry\n"
    "_ult_wcary_entry:\n"                       // replaces "mov [ebx + 0x511420], eax" (edx live: kept)
    "    push edx\n"
    "    imul dword ptr [_g_view_e16]\n"
    "    shrd eax, edx, 16\n"
    "    pop edx\n"
    "    mov dword ptr [ebx + 0x511420], eax\n"
    "    ret\n"
    ".globl _ult_wlod_entry\n"
    "_ult_wlod_entry:\n"                        // as the game's 0x447b80 (eax the view, edx the distance)
    "    mov dword ptr [_g_wlod_view], eax\n"
    "    cmp dword ptr [eax], 1\n"               // the mirror with MirrorDetail=1: the game's rule as for a main view
    "    jne 3f\n"
    "    cmp dword ptr [_g_mirror_lod], 0\n"
    "    je 3f\n"
    "    mov eax, offset _g_lod_main_view\n"
    "    call dword ptr [_g_wlod_orig]\n"
    "    cmp dword ptr [_g_track_hi], 0\n"
    "    je 1f\n"
    "    mov eax, 2\n"
    "    ret\n"
    "3:  call dword ptr [_g_wlod_orig]\n"
    "    cmp dword ptr [_g_track_hi], 0\n"
    "    je 1f\n"
    "    push edx\n"
    "    mov edx, dword ptr [_g_wlod_view]\n"
    "    cmp dword ptr [edx], 1\n"               // the mirror keeps the game's choice
    "    pop edx\n"
    "    je 1f\n"
    "    mov eax, 2\n"
    "1:  ret\n"
    ".globl _ult_obj1_entry\n"
    "_ult_obj1_entry:\n"                        // as 0x46f550; the flag (4th stack argument) at [esp + 0x10]
    "    cmp dword ptr [esp + 0x10], 0\n"
    "    je 2f\n"
    "    cmp dword ptr [_g_view_e16], 0x10000\n"
    "    je 2f\n"
    "    pushad\n"
    "    push ecx\n"
    "    push ebx\n"
    "    push edx\n"
    "    push eax\n"
    "    call _ult_world_obj\n"
    "    add esp, 16\n"
    "    popad\n"
    "    cmp dword ptr [_g_obj_vis], 0\n"
    "    je 3f\n"
    "    mov dword ptr [esp + 0x10], 0\n"       // in the picture: the game's routine without its test
    "2:  jmp dword ptr [_g_obj1_orig]\n"
    "3:  xor eax, eax\n"                        // out, as the game's routine returns
    "    ret 0x10\n"
    ".globl _ult_obj2_entry\n"
    "_ult_obj2_entry:\n"                        // as 0x46f670 (2 stack arguments)
    "    cmp dword ptr [_g_view_e16], 0x10000\n"
    "    je 2f\n"
    "    pushad\n"
    "    push ecx\n"
    "    push ebx\n"
    "    push edx\n"
    "    push eax\n"
    "    call _ult_world_obj\n"
    "    add esp, 16\n"
    "    popad\n"
    "    cmp dword ptr [_g_obj_vis], 0\n"
    "    je 3f\n"
    "    push esi\n"                            // the game's prologue up to its test, then on past it
    "    push edi\n"
    "    push ebp\n"
    "    sub esp, 4\n"
    "    mov edi, dword ptr [esp + 0x18]\n"
    "    mov esi, ecx\n"
    "    mov ecx, dword ptr [esp + 0x14]\n"
    "    sub ecx, 0xa0000\n"
    "    mov ebp, dword ptr [eax]\n"
    "    mov dword ptr [esp + 0x14], ecx\n"
    "    jmp dword ptr [_g_obj2_after]\n"
    "2:  jmp dword ptr [_g_obj2_orig]\n"
    "3:  xor eax, eax\n"
    "    ret 8\n"
    ".globl _ult_wblocks_entry\n"
    "_ult_wblocks_entry:\n"                     // as the call at 0x44672a: eax the view, edx the list
    "    pushad\n"
    "    push edx\n"
    "    push eax\n"
    "    call _ult_world_dd_pre\n"
    "    add esp, 8\n"
    "    popad\n"
    "    mov edx, dword ptr [_g_wblocks_list]\n"
    "    call dword ptr [_g_wblocks_orig]\n"
    "    pushad\n"
    "    call _ult_world_dd_post\n"
    "    popad\n"
    "    ret\n"
    ".globl _ult_list_entry\n"
    "_ult_list_entry:\n"                        // jumped to from 0x46f780 (its first 5 bytes, 5 pushes, replaced)
    "    cmp dword ptr [_g_view_e16], 0x10000\n"
    "    je 1f\n"
    "    cmp dword ptr [esp + 0x10], 0\n"       // no test asked: the game's routine is the same
    "    je 1f\n"
    "    pushad\n"
    "    push dword ptr [esp + 0x30]\n"         // test flag
    "    push dword ptr [esp + 0x30]\n"         // depth
    "    push dword ptr [esp + 0x2c]\n"         // the list
    "    call _ult_world_list\n"
    "    add esp, 12\n"
    "    popad\n"
    "    xor eax, eax\n"                        // as the game's routine leaves it
    "    ret 0x10\n"
    "1:  push ebx\n"
    "    push ecx\n"
    "    push edx\n"
    "    push esi\n"
    "    push edi\n"
    "    jmp dword ptr [_g_list_cont]\n"
    ".globl _ult_pool_alloc_entry\n"
    "_ult_pool_alloc_entry:\n"                  // as 0x42ed80: eax where the size goes; returns the block in eax
    "    cmp dword ptr [_g_pool_buf], 0\n"
    "    je 1f\n"
    "    mov dword ptr [eax], 0x2bc000\n"
    "    mov eax, dword ptr [_g_pool_buf]\n"
    "    ret\n"
    "1:  jmp dword ptr [_g_pool_alloc_orig]\n"
    ".globl _ult_pool_free_entry\n"
    "_ult_pool_free_entry:\n"                   // as 0x42ed70: eax the block; ours is kept for the next race
    "    cmp eax, dword ptr [_g_pool_buf]\n"
    "    je 1f\n"
    "    jmp dword ptr [_g_pool_free_orig]\n"
    "1:  ret\n"
    ".globl _ult_wcars_entry\n"
    "_ult_wcars_entry:\n"
    "    mov dword ptr [_g_wcars_view], eax\n"   // the view (for the debug log)
    "    pushad\n"
    "    call _ult_world_cars_before\n"
    "    popad\n"
    "    call dword ptr [_g_wcars_orig]\n"
    "    pushad\n"
    "    call _ult_world_cars_after\n"
    "    popad\n"
    "    ret\n"
    ".att_syntax\n");
extern "C" void ult_wedge_entry(void), ult_wcarx_entry(void), ult_wcary_entry(void), ult_wlod_entry(void), ult_wcars_entry(void);
extern "C" void ult_pool_alloc_entry(void), ult_pool_free_entry(void), ult_obj1_entry(void), ult_obj2_entry(void), ult_list_entry(void), ult_wblocks_entry(void);
static_assert(E_POOL_NEW == 0x2bc000u, "pool size written in the stub");

static int write_code(u32 va, const u8 *b, int n)
{
    DWORD old;
    if (!VirtualProtect((void *)va, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 0; i < n; i++) ((volatile u8 *)va)[i] = b[i];
    VirtualProtect((void *)va, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, n);
    return 1;
}

static int call_is(u32 va, u32 target)
{
    volatile u8 *p = (volatile u8 *)va;
    return p[0] == 0xe8 && va + 5 + *(volatile u32 *)(va + 1) == target;
}

static int set_call(u32 va, void (*fn)(void), int nop)
{
    u8 b[6];
    b[0] = 0xe8; *(u32 *)(b + 1) = (u32)(void *)fn - (va + 5); b[5] = 0x90;
    return write_code(va, b, nop ? 6 : 5);
}

// Windows NT, supported exe (from ult_compat_apply). Every site is checked before any is written.
int ult_world_apply(void)
{
    static const u8 carx[6] = { 0x89, 0x83, 0x1c, 0x14, 0x51, 0x00 }, cary[6] = { 0x89, 0x83, 0x20, 0x14, 0x51, 0x00 };
    int ok = call_is(E_CORNERS_CALL, E_CORNERS_FN) && call_is(E_LOD_CALL1, E_LOD_FN) && call_is(E_LOD_CALL2, E_LOD_FN)
             && call_is(E_CARS_CALL, E_CARS_FN);
    for (int i = 0; i < 6; i++) ok = ok && ((volatile u8 *)E_CARX_SITE)[i] == carx[i] && ((volatile u8 *)E_CARY_SITE)[i] == cary[i];
    ok = ok && call_is(E_POOL_ALLOC_CALL, E_POOL_ALLOC_FN) && call_is(E_POOL_FREE_CALL, E_POOL_FREE_FN);
    ok = ok && call_is(E_OBJ1_CALL, E_OBJ1_FN) && call_is(E_OBJ2_CALL, E_OBJ2_FN);
    {   // the two routines' prologues and tests as read (the second's prologue is repeated in our entry)
        static const u8 o2[0x1c] = { 0x56, 0x57, 0x55, 0x83, 0xec, 0x04, 0x8b, 0x7c, 0x24, 0x18, 0x89, 0xce, 0x8b, 0x4c, 0x24, 0x14,
                                     0x81, 0xe9, 0x00, 0x00, 0x0a, 0x00, 0x8b, 0x28, 0x89, 0x4c, 0x24, 0x14 };
        for (int i = 0; i < 0x1c; i++) ok = ok && ((volatile u8 *)E_OBJ2_FN)[i] == o2[i];
        static const u8 o1[0x1a] = { 0x56, 0x57, 0x55, 0x83, 0xec, 0x04, 0x8b, 0x7c, 0x24, 0x14, 0x89, 0xd6, 0x89, 0xca, 0x8b, 0x4c,
                                     0x24, 0x20, 0x81, 0xef, 0x00, 0x00, 0x0a, 0x00, 0x85, 0xc9 };
        for (int i = 0; i < 0x1a; i++) ok = ok && ((volatile u8 *)E_OBJ1_FN)[i] == o1[i];
    }
    {
        static const u8 l0[8] = { 0x53, 0x51, 0x52, 0x56, 0x57, 0x55, 0x83, 0xec };
        for (int i = 0; i < 8; i++) ok = ok && ((volatile u8 *)E_LIST_FN)[i] == l0[i];
    }
    // the block renderer's call: the game's, or the debug measurement's entry already on it (chained)
    ok = ok && *(volatile u8 *)E_BLOCKS_CALL == 0xe8;
    ok = ok && *(volatile u8 *)(E_CAR_NODES - 2) == 0x83 && *(volatile u8 *)(E_CAR_NODES - 1) == 0xf8 && *(volatile u8 *)E_CAR_NODES == 0x32
         && *(volatile u8 *)(E_CAR_DIST - 1) == 0xb8 && *(volatile u32 *)E_CAR_DIST == 0xc80000u
         && *(volatile u8 *)(E_CAR_MDIST - 1) == 0xbf && *(volatile u32 *)E_CAR_MDIST == 0x960000u;
    static const u8 marks_cmp[3] = { 0x83, 0xfe, 0x0a };
    static const struct { u32 va; u8 op[3]; u32 disp; } marks_use[4] = {
        { E_MARKS_USE1, { 0x8b, 0x0c, 0xd5 }, E_MARKS_TABLE + 4 }, { E_MARKS_USE2, { 0x8b, 0x1c, 0xd5 }, E_MARKS_TABLE },
        { E_MARKS_USE3, { 0x89, 0x0c, 0xf5 }, E_MARKS_TABLE }, { E_MARKS_USE4, { 0x89, 0x0c, 0xf5 }, E_MARKS_TABLE + 4 } };
    for (int i = 0; i < 3; i++) ok = ok && ((volatile u8 *)(E_MARKS_CMP - 2))[i] == marks_cmp[i];
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i < 3; i++) ok = ok && ((volatile u8 *)(marks_use[k].va - 3))[i] == marks_use[k].op[i];
        ok = ok && *(volatile u32 *)marks_use[k].va == marks_use[k].disp;
    }
    if (!ok) { ult_log("world: track and car code not as expected; world detail not applied"); return 0; }
    int n = set_call(E_CORNERS_CALL, ult_wedge_entry, 0) + (set_call(E_CARX_SITE, ult_wcarx_entry, 1) & set_call(E_CARY_SITE, ult_wcary_entry, 1))
            + (set_call(E_OBJ1_CALL, ult_obj1_entry, 0) & set_call(E_OBJ2_CALL, ult_obj2_entry, 0));
    {
        u8 j[5];
        j[0] = 0xe9; *(u32 *)(j + 1) = (u32)(void *)ult_list_entry - (E_LIST_FN + 5);
        n += write_code(E_LIST_FN, j, 5);
    }
    int m = set_call(E_LOD_CALL1, ult_wlod_entry, 0) + set_call(E_LOD_CALL2, ult_wlod_entry, 0) + set_call(E_CARS_CALL, ult_wcars_entry, 0);
    g_wblocks_orig = E_BLOCKS_CALL + 5 + *(volatile u32 *)(E_BLOCKS_CALL + 1);
    int dd = set_call(E_BLOCKS_CALL, ult_wblocks_entry, 0);
    g_car_ok = dd;
    int marks = 1;
    for (int k = 0; k < 4; k++) {
        u8 d[4];
        *(u32 *)d = (u32)&g_marks_table[0] + (marks_use[k].disp - E_MARKS_TABLE);
        marks &= write_code(marks_use[k].va, d, 4);
    }
    {
        u8 lim = E_MARKS_MAX;
        marks &= write_code(E_MARKS_CMP, &lim, 1);
    }
    // the pool's block from Windows (VirtualAlloc looked up here: Windows NT only, so no new import)
    typedef void *(__stdcall *valloc_fn)(void *, unsigned long, unsigned long, unsigned long);
    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    valloc_fn va = k32 ? (valloc_fn)GetProcAddress(k32, "VirtualAlloc") : 0;
    if (!g_pool_buf && va) g_pool_buf = (u32)va(0, E_POOL_NEW, 0x3000 /* MEM_COMMIT | MEM_RESERVE */, 0x04 /* PAGE_READWRITE */);
    int pool = g_pool_buf && (set_call(E_POOL_ALLOC_CALL, ult_pool_alloc_entry, 0) & set_call(E_POOL_FREE_CALL, ult_pool_free_entry, 0));
    ult_log("world: %d of 4 edge tests widened to the picture shown (track blocks, cars, cars and objects into the render list, polygon lists); %d of 3 detail hooks (TrackDetail, CarDetail); "
            "render pool %s; road markings for up to %d blocks a frame; draw distance %s (main view and mirror)", n, m,
            pool ? "2.8 MB (4 times the game's)" : "left at the game's 700 KB", marks ? E_MARKS_MAX : 10,
            dd ? "hooked (DrawDistance from nfs2glide.dll, logged at each race)" : "not hooked");
    return n + m + pool + marks + dd;
}

#ifdef ULT_TEST
// emulator tests: the draw distance's list and camera values for one call (pre with stage 0, post with 1),
// and the AI cars' limits (stage 2)
extern "C" u32 __stdcall ult_test_dd(int stage, const int *view, short *list)
{
    if (stage == 0) { ult_world_dd_pre(view, list); return g_wblocks_list; }
    if (stage == 2) { ult_world_cars_before(); return 0; }
    ult_world_dd_post();
    return 0;
}

// emulator tests: apply, and set the width factor the view would have and the settings (as g_test_force)
extern "C" int __stdcall ult_test_world(int e16, int settings)
{
    static int applied;
    g_view_e16 = e16;
    g_test_force = settings;
    g_track_hi = wset(0); g_mirror_lod = wset(3);
    if (!applied) applied = ult_world_apply() == 10;
    g_track_hi = wset(0); g_mirror_lod = wset(3);
    return applied;
}
#endif
