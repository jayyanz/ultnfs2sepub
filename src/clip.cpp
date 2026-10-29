// Clip area for the cockpit view (wedges across the horizon and torn trees on
// Proving Grounds).
//
// The cockpit view's 3D window starts above the top of the screen (y -40 to 440; the bumper view's
// is 0 to 480). The game's polygon clipping goes wrong at a negative top edge: neighbouring polygons
// no longer meet, leaving wedges where the background shows through, and parts of polygons go
// missing. The 3dfx version never used a cockpit view, so this was never hit.
//
// Fix: after the game sets the clip area (called once from the view set-up), a top edge above the
// screen is moved down to the top of the screen, y = 0. Nothing above y = 0 is
// visible anyway (the Glide clip window crops it), so the picture is unchanged apart from the
// faults. Other views never have a negative top edge and are left as they are.
#include "common.h"
#include "game.h"

volatile u32 g_clip_orig = G_CLIPSET;
static int g_clip_logged;

extern "C" void ult_clip_fix(void)
{
    u32 *top = (u32 *)G_CLIP_TOP, *top2 = (u32 *)G_CLIP_TOP2;
    if ((*top & 0x80000000u) && (*top & 0x7fffffffu)) {          // negative float, not -0
        if (!g_clip_logged) { g_clip_logged = 1; ult_log("clip: top edge above the screen moved to y = 0"); }
        *top = 0;
    }
    if ((*top2 & 0x80000000u) && (*top2 & 0x7fffffffu)) *top2 = 0;
}

// Replaces the call that sets the clip area (6 stack arguments, stdcall): copy the arguments, call
// the game's routine, then fix the area. Registers as the game's routine leaves them.
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_clip_entry\n"
    "_ult_clip_entry:\n"
    "    push dword ptr [esp + 0x18]\n"
    "    push dword ptr [esp + 0x18]\n"
    "    push dword ptr [esp + 0x18]\n"
    "    push dword ptr [esp + 0x18]\n"
    "    push dword ptr [esp + 0x18]\n"
    "    push dword ptr [esp + 0x18]\n"
    "    call dword ptr [_g_clip_orig]\n"
    "    pushad\n"
    "    call _ult_clip_fix\n"
    "    popad\n"
    "    ret 0x18\n"
    ".att_syntax\n");
