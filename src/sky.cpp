// Cloud layer fixes for the cockpit camera (C++ port of the tested assembly fix).
//
// The cloud layer is seen edge-on from the level cockpit camera. Corners just in front of or behind
// the eye project to bogus points, and the game's clipping leaves seams: white streaks and wedges
// in the sky. Two fixes, cockpit camera (mode 0) only:
//  1. sky_q, at the first corner's "z == 0 -> 1" site: clip the quad against z = zn, just in
//     front of the projection limit, moving each corner closer than zn along a quad edge.
//  2. sky_scissor, once all four corners are projected: if the quad is not rejected and no
//     corner is far off screen, clear the off-screen clip codes so the quad is drawn whole and
//     the Voodoo's clip window crops it, instead of the 2D clipper.
//
// The hook entry points are small assembly stubs (register and stack interface of the game's
// code at those sites); the logic is in C++. Arithmetic is done in long double on the x87, as the
// assembly did, so results are identical under the game's FPU settings.
#include "common.h"
#include "game.h"

static int g_sky_nfix;          // quads changed (diagnostics)

// x87 "fistp": round with the current FPU rounding mode, as the assembly did
static inline int fist(long double v)
{
    int r;
    __asm__ ("fistpl %0" : "=m"(r) : "t"(v) : "st");
    return r;
}

// frame: the caller's stack, corner i at frame[3*i + 0..2] = x, y, z (16.16 fixed point)
extern "C" void ult_sky_clip(int *frame)
{
    if (GAME_U8(G_CAMMODE0) != 0) return;
    int lim = GAME_I32(G_SKYLIM);              // projection limit (float; positive)
    if (lim <= 0) return;
    float limf = GAME_F32(G_SKYLIM);
    int zn = fist(65536.0L / (long double)limf * 1.0625L);
    if (zn + 1 <= 0) return;                    // as the assembly: "inc eax / jle"
    zn = zn + 1;

    int qx[4], qy[4], qz[4], nx[4], ny[4], nz[4];
    int behind = 0, i;
    for (i = 0; i < 4; i++) { qx[i] = frame[3 * i]; qy[i] = frame[3 * i + 1]; qz[i] = frame[3 * i + 2]; }
    for (i = 0; i < 4; i++) if (qz[i] < zn) behind |= 1 << i;
    if (behind == 0 || behind == 15) return;    // all in front, or all behind (game skips it)
    g_sky_nfix++;
    for (i = 0; i < 4; i++) {
        if (!(behind & (1 << i))) { nx[i] = qx[i]; ny[i] = qy[i]; nz[i] = qz[i]; continue; }
        // neighbour in front: previous corner, else next, else the diagonal one
        int f = (i + 3) & 3;
        if (behind & (1 << f)) { f = (i + 1) & 3; if (behind & (1 << f)) f = (i + 2) & 3; }
        long double t = ((long double)zn - qz[i]) / ((long double)qz[f] - qz[i]);
        nx[i] = fist(((long double)qx[f] - qx[i]) * t + qx[i]);
        ny[i] = fist(((long double)qy[f] - qy[i]) * t + qy[i]);
        nz[i] = zn;
    }
    for (i = 0; i < 4; i++) { frame[3 * i] = nx[i]; frame[3 * i + 1] = ny[i]; frame[3 * i + 2] = nz[i]; }
}

// entry: the drawer's quad entry; four corner records 0x30 apart from +0x34:
// screen x (float) +0, screen y (float) +4, clip code (byte) +0x14
extern "C" void ult_sky_scissor(u8 *entry)
{
    const float SAFE = 1900.0f;                 // pixels; the Voodoo clips the rest
    if (GAME_U8(G_CAMMODE0) != 0) return;
    u8 *c = entry + 0x34;
    if (c[0x14] & c[0x44] & c[0x74] & c[0xa4]) return;          // rejected anyway
    for (int i = 0; i < 4; i++) {
        u8 *r = c + 0x30 * i;
        if (r[0x14] & 0x10) return;                             // behind the eye: leave to the clipper
        float x = *(float *)r, y = *(float *)(r + 4);
        if (__builtin_fabsf(x) > SAFE) return;
        if (__builtin_fabsf(y) > SAFE) return;
    }
    c[0x14] = c[0x44] = c[0x74] = c[0xa4] = 0;
    g_sky_nfix++;
}

// ---- hook entry stubs ----
// Sky site 1 (first corner, frame slot 0x08): clip, then the original "z == 0 -> 1" rule for this
// corner (flags as before). Sites 2 to 4 (slots 0x14, 0x20, 0x2c): the original rule only.
// Sky scissor: our check, then the original compare it replaces.
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_sky_q_entry\n"
    "_ult_sky_q_entry:\n"
    "    pushad\n"
    "    lea  eax, [esp + 36]\n"            // caller's esp: corner 0 at [eax]
    "    push eax\n"
    "    call _ult_sky_clip\n"
    "    add  esp, 4\n"
    "    popad\n"
    "    cmp  dword ptr [esp + 4 + 0x08], 0\n"
    "    jne  1f\n"
    "    mov  dword ptr [esp + 4 + 0x08], 1\n"
    "1:  ret\n"
    ".globl _ult_sky_z14_entry\n"
    "_ult_sky_z14_entry:\n"
    "    cmp  dword ptr [esp + 4 + 0x14], 0\n"
    "    jne  1f\n"
    "    mov  dword ptr [esp + 4 + 0x14], 1\n"
    "1:  ret\n"
    ".globl _ult_sky_z20_entry\n"
    "_ult_sky_z20_entry:\n"
    "    cmp  dword ptr [esp + 4 + 0x20], 0\n"
    "    jne  1f\n"
    "    mov  dword ptr [esp + 4 + 0x20], 1\n"
    "1:  ret\n"
    ".globl _ult_sky_z2c_entry\n"
    "_ult_sky_z2c_entry:\n"
    "    cmp  dword ptr [esp + 4 + 0x2c], 0\n"
    "    jne  1f\n"
    "    mov  dword ptr [esp + 4 + 0x2c], 1\n"
    "1:  ret\n"
    ".globl _ult_sky_scissor_entry\n"
    "_ult_sky_scissor_entry:\n"
    "    pushad\n"
    "    push dword ptr [esp + 32 + 4 + 0x30]\n"   // the quad entry
    "    call _ult_sky_scissor\n"
    "    add  esp, 4\n"
    "    popad\n"
    "    cmp  dword ptr [esp + 4 + 0x6c], 0\n"
    "    ret\n"
    ".att_syntax\n");
