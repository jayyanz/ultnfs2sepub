// Cockpit for NFS2SEA.EXE, applied in memory from the DLL. The exe on disk is never changed.
//
// Patches written at start-up (on the game's first Glide call, exe hash checked first): the
// cockpit camera (camera.cpp), the dash hooks (dash.cpp, sky.cpp), the cockpit view clip area
// (clip.cpp), the CD check and the data folders (cdpath.cpp), and the night check (night.cpp).
// Every site is checked against its original bytes, and call sites against their original targets,
// before anything is written; if any differs, nothing is written and the game runs on plain
// pass-through.
#include "common.h"
#include "game.h"

// C++ hook entry points
extern "C" void ult_cam_case0(void);
extern "C" void ult_inst_read_entry(void);
extern "C" int  ult_cd_fix_paths(void);
extern "C" void ult_dash_unload_entry(void);
extern "C" void ult_clip_entry(void);
extern "C" void ult_dash_setup_entry(void), ult_dash_hook_entry(void), ult_mirror_pos_entry(void),
               ult_mirror_rect_entry(void), ult_border_entry(void);
extern "C" void ult_night_hrz_entry(void), ult_night_end_entry(void);
#ifdef ULT_DEBUG
extern "C" void ult_movie_entry(void), ult_movie_chunk_entry(void), ult_movie_fatal_entry(void);
#endif
extern "C" void ult_sky_q_entry(void), ult_sky_z14_entry(void), ult_sky_z20_entry(void),
               ult_sky_z2c_entry(void), ult_sky_scissor_entry(void);

// The patch sites in one table, per exe version; only one version for now.
struct ExeAddrs {
    u32 cam_gate;        // camera-cycle gate: jne -> jmp lets the cycle reach mode 0
    u32 cam_table0;      // camera switch jump table, entry for mode 0
    u32 dash_setup;      // race setup stub: "ret"
    u32 dash_unload;     // race-end cockpit unload stub: "ret"
    u32 dash_hook;       // frame layer 2, before the HUD: "call 0x456f20"
    u32 dash_hook_orig;  //   its original target
    u32 mirror_pos;      // mirror-position stub
    u32 mirror_rect;     // constant mirror clear rect
    u32 border_hook;     // "call 0x47a040", 3dfx mirror border
    u32 border_orig;
    u32 sky_site[4];     // cloud grid "z == 0 -> 1" sites
    u32 sky_scissor;     // "cmp dword [esp+0x6c], 0"
    u32 cd_check;        // start-up CD check: first byte -> "ret"
    u32 inst_read;       // "call 0x4627f0" (read INSTALL.WIN), data folder paths fixed after it
    u32 inst_read_orig;
    u32 clip_call;       // view set-up: "call 0x431f50" (sets the clip area)
    u32 clip_orig;
    u32 hrz_call;        // race load: "call 0x42ce30" (horizon file), night check after it (night.cpp)
    u32 hrz_orig;
    u32 race_unload;     // race teardown: "call 0x4579e0" (cockpit unload), night race end before it
    u32 race_unload_orig;
    u32 title_movie;     // debug build: "jne" past the start-up title movie (titleav.dct) -> "jmp"
#ifdef ULT_DEBUG
    u32 movie_attract;   // debug build: "call 0x422830" (movie player), attract loop
    u32 movie_car;       //   the same, car showcase
    u32 movie_orig;
    u32 movie_chunk;     // debug build: "call 0x422c00", the movie's first-chunk wait
    u32 movie_chunk_orig;
    u32 movie_fatal;     // debug build: "call 0x482560" (fatal error), no first chunk
    u32 movie_fatal_orig;
#endif
};

static const ExeAddrs SEA_SE = {
    0x449996, 0x44afe0,
    0x475c20, 0x475bf0, 0x46df18, 0x456f20, 0x475bc0, 0x46e093, 0x479d11, 0x47a040,
    { 0x42b643, 0x42b76b, 0x42b898, 0x42b9c5 }, 0x42bae4,
    0x42e310, 0x42e7f1, 0x4627f0,
    0x47edfa, 0x431f50,
    0x461bdd, 0x42ce30,
    0x46db9b, 0x4579e0,
    0x4081e6,
#ifdef ULT_DEBUG
    0x40d767, 0x412d46, 0x422830, 0x4228f8, 0x422c00, 0x42293f, 0x482560,
#endif
};

// ---- patch list ----
enum { P_BYTES, P_JMP, P_CALL, P_ADDR };
struct Patch {
    const char *what;
    u32 va;
    u8  orig[25]; u32 olen;     // bytes that must be there
    int kind;
    u32 unused;
    u32 len;                    // bytes written (rest of a P_JMP/P_CALL is NOPs)
    const u8 *data;             // P_BYTES: new bytes
    void (*fn)(void);           // P_JMP / P_CALL: target; P_ADDR: address written as a dword
};

static const u8 b_jmp_short[1] = { 0xeb };
static const u8 b_ret[1] = { 0xc3 };

static Patch g_patches[] = {
    { "camera gate", 0, { 0x75, 0x07, 0x89, 0xd0 }, 4, P_BYTES, 0, 1, b_jmp_short, 0 },
    { "camera table, mode 0", 0, { 0x27, 0xb1, 0x44, 0x00 }, 4, P_ADDR, 0, 4, 0, ult_cam_case0 },
    { "dash setup", 0, { 0xc3, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 }, 16, P_JMP, 0, 5, 0, ult_dash_setup_entry },
    { "dash unload", 0, { 0xc3, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 }, 16, P_JMP, 0, 5, 0, ult_dash_unload_entry },
    { "dash hook", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_dash_hook_entry },
    { "mirror position", 0, { 0xc7,0x00,0,0,0,0, 0xc7,0x02,0,0,0,0, 0xc7,0x03,0,0,0,0, 0xc3 }, 19, P_JMP, 0, 5, 0, ult_mirror_pos_entry },
    { "mirror rect", 0, { 0xb9,0x46,0,0,0, 0xbb,0x96,0,0,0, 0xba,0x28,0,0,0, 0xb8,0xe6,0x01,0,0, 0xe8,0xc4,0,0,0 }, 25, P_CALL, 0, 20, 0, ult_mirror_rect_entry },
    { "mirror border", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_border_entry },
    { "sky site 1", 0, { 0x85,0xff,0x75,0x08,0xc7,0x44,0x24,0x08,1,0,0,0 }, 12, P_CALL, 0, 12, 0, ult_sky_q_entry },
    { "sky site 2", 0, { 0x85,0xd2,0x75,0x08,0xc7,0x44,0x24,0x14,1,0,0,0 }, 12, P_CALL, 0, 12, 0, ult_sky_z14_entry },
    { "sky site 3", 0, { 0x85,0xdb,0x75,0x08,0xc7,0x44,0x24,0x20,1,0,0,0 }, 12, P_CALL, 0, 12, 0, ult_sky_z20_entry },
    { "sky site 4", 0, { 0x85,0xc0,0x75,0x08,0xc7,0x44,0x24,0x2c,1,0,0,0 }, 12, P_CALL, 0, 12, 0, ult_sky_z2c_entry },
    { "sky scissor", 0, { 0x83,0x7c,0x24,0x6c,0x00 }, 5, P_CALL, 0, 5, 0, ult_sky_scissor_entry },
    // CD check: skipped ("ret" as its first byte; it takes no arguments and returns nothing)
    { "CD check", 0, { 0x53,0x51,0x52,0x56,0x57,0x55, 0x81,0xec,0x24,0x01,0x00,0x00 }, 12, P_BYTES, 0, 1, b_ret, 0 },
    // Data folders left on the disc read from the game folder when copied there (cdpath.cpp)
    { "data folders", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_inst_read_entry },
    // Cockpit view clip area: top edge above the screen moved to y = 0 (clip.cpp)
    { "clip area", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_clip_entry },
    // Night driving: N checked after the horizon file is loaded (night.cpp)
    { "night check", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_night_hrz_entry },
    // Night race end from the race teardown, so split screen races end too (night.cpp)
    { "night race end", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_night_end_entry },
#ifdef ULT_DEBUG
    // Debug build only: skip the intro movie (a conditional jump made unconditional)
    { "intro movie skip (debug build)", 0, { 0x75,0x14, 0xe8,0x13,0xc5,0x06,0x00, 0xb8,0xa0,0x62,0x4c,0x00 }, 12, P_BYTES, 0, 1, b_jmp_short, 0 },
    // Debug build only: movie diagnostics (debug/moviediag.cpp)
    { "movie log, attract (debug build)", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_movie_entry },
    { "movie log, car showcase (debug build)", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_movie_entry },
    { "movie first chunk log (debug build)", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_movie_chunk_entry },
    { "movie error log (debug build)", 0, { 0xe8 }, 1, P_CALL, 0, 5, 0, ult_movie_fatal_entry },
#endif
};
#define NPATCH (sizeof g_patches / sizeof g_patches[0])

static void fill_addresses(const ExeAddrs &a)
{
    g_patches[0].va = a.cam_gate;
    g_patches[1].va = a.cam_table0;
    g_patches[2].va = a.dash_setup;
    g_patches[3].va = a.dash_unload;
    g_patches[4].va = a.dash_hook;
    g_patches[5].va = a.mirror_pos;
    g_patches[6].va = a.mirror_rect;
    g_patches[7].va = a.border_hook;
    for (int i = 0; i < 4; i++) g_patches[8 + i].va = a.sky_site[i];
    g_patches[12].va = a.sky_scissor;
    g_patches[13].va = a.cd_check;
    g_patches[14].va = a.inst_read;
    g_patches[15].va = a.clip_call;
    g_patches[16].va = a.hrz_call;
    g_patches[17].va = a.race_unload;
#ifdef ULT_DEBUG
    g_patches[18].va = a.title_movie;
    g_patches[19].va = a.movie_attract;
    g_patches[20].va = a.movie_car;
    g_patches[21].va = a.movie_chunk;
    g_patches[22].va = a.movie_fatal;
#endif
}

// Test builds read and write a copy of the exe image placed elsewhere; 0 in the real DLL.
static u32 g_img_delta;
static u8 *at(u32 va) { return (u8 *)(va + g_img_delta); }

static u32 rel32_target(u32 va) { return va + 5 + *(const u32 *)at(va + 1); }

// call sites must still call their original targets
static int check_call_target(const Patch &p, const ExeAddrs &a)
{
    if (p.va == a.dash_hook) return rel32_target(p.va) == a.dash_hook_orig;
    if (p.va == a.border_hook) return rel32_target(p.va) == a.border_orig;
    if (p.va == a.inst_read) return rel32_target(p.va) == a.inst_read_orig;
    if (p.va == a.clip_call) return rel32_target(p.va) == a.clip_orig;
    if (p.va == a.hrz_call) return rel32_target(p.va) == a.hrz_orig;
    if (p.va == a.race_unload) return rel32_target(p.va) == a.race_unload_orig;
#ifdef ULT_DEBUG
    if (p.va == a.movie_attract || p.va == a.movie_car) return rel32_target(p.va) == a.movie_orig;
    if (p.va == a.movie_chunk) return rel32_target(p.va) == a.movie_chunk_orig;
    if (p.va == a.movie_fatal) return rel32_target(p.va) == a.movie_fatal_orig;
#endif
    return 1;
}

static int write_code(u32 va, const u8 *bytes, u32 n)
{
    DWORD old;
    void *p = at(va);
    if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    ult_memcpy(p, bytes, n);
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return 1;
}

// Returns 1 if the cockpit was applied.
int ult_cockpit_apply(void)
{
    const ExeAddrs &a = SEA_SE;
    u32 i, k;
    fill_addresses(a);
    // 1. check every site before writing anything
    for (i = 0; i < NPATCH; i++) {
        const Patch &p = g_patches[i];
        const u8 *mem = at(p.va);
        int ok = 1;
        for (k = 0; k < p.olen; k++) if (mem[k] != p.orig[k]) ok = 0;
        if (ok && (p.kind == P_JMP || p.kind == P_CALL)) ok = check_call_target(p, a);
        if (!ok) {
            ult_log("cockpit NOT applied: unexpected bytes at %08lx (%s)", (unsigned long)p.va, p.what);
            return 0;
        }
    }
    // 2. write the patches
    for (i = 0; i < NPATCH; i++) {
        const Patch &p = g_patches[i];
        u8 buf[32];                 // P_JMP / P_CALL: opcode, rel32, NOPs (len <= 20); P_ADDR: dword
        const u8 *src = buf;
        u32 target = (u32)p.fn;
        if (p.kind == P_BYTES) src = p.data;
        else if (p.kind == P_ADDR) ult_memcpy(buf, &target, 4);
        else {
            buf[0] = p.kind == P_JMP ? 0xe9 : 0xe8;
            *(u32 *)(buf + 1) = target - (p.va + 5);
            for (k = 5; k < p.len; k++) buf[k] = 0x90;
        }
        if (!write_code(p.va, src, p.len)) {
            ult_log("cockpit: write FAILED at %08lx (%s); game may be unstable", (unsigned long)p.va, p.what);
            return 0;
        }
    }
    ult_log("cockpit applied: %lu patches (C++)", (unsigned long)NPATCH);
    // INSTALL.WIN may already have been read if Glide was first called after it; fix the paths now
    // (otherwise the hooked call does it when the game reads the file)
    if (!g_img_delta) ult_cd_fix_paths();
    return 1;
}

#ifdef ULT_TEST
// Test builds only (tests/): apply to a copy of the NFS2SEA.EXE image the test has placed at
// another address (img_delta = where it is - 0x400000). Bytes written are those the game gets.
extern "C" int __stdcall ult_test_apply(u32 img_delta, int unused)
{
    (void)unused;
    g_img_delta = img_delta;
    return ult_cockpit_apply();
}
extern "C" u32 __stdcall ult_test_base(void) { return 0; }
#endif
