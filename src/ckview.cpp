// Cockpit views in the camera cycle (Release 9), Windows NT only.
//
// On a wide picture the cockpit (camera mode 0) can be drawn two ways: 4:3 with side bars, or cropped (the dash
// across the full width). The camera key now steps through both: ... 3, cockpit 4:3, cockpit cropped, 1 ...
// (backwards the other way round). At 4:3, in split screen and without nfs2glide.dll the cycle is the game's.
// Which cockpit view is drawn is nfs2glide.dll's CockpitView flag (nfs2glide_setting MS_COCKPIT_43).
//
// The game steps the mode byte at 0x449a8e (next-view table 0x50f6a9) and 0x449a6a (previous, 0x50f69c):
//     mov cl, [ecx + table]        ecx = the current mode, eax = player x 0x110
//     mov [eax + 0x4d3a98], cl
// Both pairs (12 bytes) call our stub instead, which writes the mode itself.
//
// The last view is remembered: the game keeps it in HUDCON.DAT (offset 0x1c, written at race end from
// 0x50fdc0) and reads it back at each one-player race start (0x457b00), where the 3dfx exe takes 0 (the
// cockpit, which it had not got) as 1. That test is removed, so a race ended in the cockpit starts in the
// cockpit. Which cockpit view is written to nfs2glide.ini (CockpitView) at race end when the cycle changed it.
#include "common.h"
#include "game.h"
#include "menu_settings.h"

typedef int (__cdecl *ck_set_fn)(int id, int op, int value);
typedef int (__cdecl *ck_k_fn)(void);
static ck_set_fn g_ckset;
static ck_k_fn g_ckk;
static int g_ck_dirty;                     // CockpitView changed by the cycle since it was last saved

static int wide_now(void)
{
    if (!g_ckset) {
        HMODULE h = GetModuleHandleA("nfs2glide.dll");
        if (!h) return 0;
        g_ckset = (ck_set_fn)GetProcAddress(h, "nfs2glide_setting");
        g_ckk = (ck_k_fn)GetProcAddress(h, "nfs2glide_wide_k");
    }
    if (!g_ckset || !g_ckk) return 0;
    int k = g_ckk();
    return k > 0 && k < 0x10000;
}

// the next mode for player (eax / 0x110), from cur, forwards (dir 1) or backwards (0)
extern "C" u32 __cdecl ult_ck_step(u32 cur, u32 player_off, int dir)
{
    const u8 *table = (const u8 *)(dir ? 0x50f6a9u : 0x50f69cu);
    u32 next = table[cur & 0xff];
    if (GAME_U32(G_SPLIT) == 1 || player_off != 0 || !wide_now()) return next;
    int ck43 = g_ckset(MS_COCKPIT_43, MSO_GET, 0);
    // forwards: 4:3 first, then cropped; backwards: cropped first, then 4:3
    int first = dir ? 1 : 0;
    if ((cur & 0xff) == 0) {
        if (ck43 == first) {               // the first cockpit view: on to the second, still mode 0
            g_ckset(MS_COCKPIT_43, MSO_SET, !first);
            g_ck_dirty = 1;
            ult_log("cockpit view: %s", first ? "cropped" : "4:3");
            return 0;
        }
        return next;                       // the second: leave the cockpit
    }
    if (next == 0) {
        if (ck43 != first) g_ck_dirty = 1;
        g_ckset(MS_COCKPIT_43, MSO_SET, first);
        ult_log("cockpit view: %s", first ? "4:3" : "cropped");
    }
    return next;
}

extern "C" void ult_ck_next_entry(void), ult_ck_prev_entry(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_ck_next_entry\n"
    "_ult_ck_next_entry:\n"
    "    pushad\n    push 1\n    push eax\n    push ecx\n    call _ult_ck_step\n    add esp, 12\n"
    "    mov ecx, dword ptr [esp + 28]\n"   // eax as it was: player x 0x110
    "    mov byte ptr [ecx + 0x4d3a98], al\n"
    "    mov byte ptr [esp + 24], al\n"     // cl as the game's code leaves it
    "    popad\n    ret\n"
    ".globl _ult_ck_prev_entry\n"
    "_ult_ck_prev_entry:\n"
    "    pushad\n    push 0\n    push eax\n    push ecx\n    call _ult_ck_step\n    add esp, 12\n"
    "    mov ecx, dword ptr [esp + 28]\n"
    "    mov byte ptr [ecx + 0x4d3a98], al\n"
    "    mov byte ptr [esp + 24], al\n"
    "    popad\n    ret\n"
    ".att_syntax\n");

static int ck_patch(u32 va, u32 table, void (*fn)(void))
{
    u8 want[12] = { 0x8a, 0x89, 0, 0, 0, 0, 0x88, 0x88, 0x98, 0x3a, 0x4d, 0x00 };
    *(u32 *)(want + 2) = table;
    for (int i = 0; i < 12; i++) if (((volatile u8 *)va)[i] != want[i]) return 0;
    u8 b[12] = { 0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
    *(u32 *)(b + 1) = (u32)(void *)fn - (va + 5);
    DWORD old;
    if (!VirtualProtect((void *)va, 12, PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 0; i < 12; i++) ((volatile u8 *)va)[i] = b[i];
    VirtualProtect((void *)va, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, 12);
    return 1;
}

// race end (dash unload): the cockpit view the cycle left, to nfs2glide.ini
static void ck_race_end(void)
{
    if (!g_ck_dirty || !g_ckset) return;
    g_ck_dirty = 0;
    int v = g_ckset(MS_COCKPIT_43, MSO_GET, 0);
    int ok = g_ckset(MS_COCKPIT_43, MSO_SAVE, 0);
    ult_log("cockpit view: %s kept in nfs2glide.ini%s", v ? "4:3" : "cropped", ok ? "" : " (could not write)");
}
extern "C" void (*g_ult_ck_race_end)(void);

// The saved view's check at race start: test ecx, ecx / je (0 taken as 1) -> test ecx, ecx / six nops
static int ck_keep_patch(void)
{
    const u32 va = 0x457bebu;
    static const u8 want[8] = { 0x85, 0xc9, 0x0f, 0x84, 0xbc, 0x01, 0x00, 0x00 };
    for (int i = 0; i < 8; i++) if (((volatile u8 *)va)[i] != want[i]) return 0;
    DWORD old;
    if (!VirtualProtect((void *)va, 8, PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 2; i < 8; i++) ((volatile u8 *)va)[i] = 0x90;
    VirtualProtect((void *)va, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, 8);
    return 1;
}

// Windows NT, supported exe (from ult_compat_apply)
int ult_ckview_apply(void)
{
    int n = ck_patch(0x449a8eu, 0x50f6a9u, ult_ck_next_entry) + ck_patch(0x449a6au, 0x50f69cu, ult_ck_prev_entry);
    int k = ck_keep_patch();
    if (k) g_ult_ck_race_end = ck_race_end;
    ult_log("cockpit views: %d of 2 camera steps hooked (4:3 and cropped cockpit in the cycle on wide screens); "
            "last view kept%s", n, k ? ", the cockpit included" : ": cockpit NOT (code not as expected)");
    return n;
}
