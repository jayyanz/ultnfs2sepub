// In-car (mode 0) camera for NFS2SEA.EXE, as in the software version: the game's bumper camera
// (mode 1) with the cockpit eye offset, then two camera fields set to the cockpit values (tilt 0
// and the cockpit flag).
//
// This is glue into the middle of a game function, so it stays as a short assembly stub. The
// camera switch's jump table entry for mode 0 is pointed here (cockpit.cpp). Game addresses are
// reached through pointers, so the stub works at any DLL address.
#include "common.h"
#include "game.h"

volatile u32 g_cam_resume = G_CAM_RESUME;
volatile u32 g_cam_mode1 = G_CAM_MODE1;

__asm__(
    ".intel_syntax noprefix\n"
    // case handler for mode 0 (Watcom: ecx = player index)
    ".globl _ult_cam_case0\n"
    "_ult_cam_case0:\n"
    "    mov  eax, ecx\n"
    "    call _ult_cam_cockpit\n"
    "    jmp  dword ptr [_g_cam_resume]\n"
    // eax = player index; callee preserves ebx, ecx, edx, esi, edi, ebp
    "_ult_cam_cockpit:\n"
    "    push eax\n"                        // player index, for the fix-up
    "    push offset _ult_cam_fixup\n"      // the mode-1 body returns into the fix-up
    "    push ebx\n"                        // the mode-1 camera's own entry, exactly
    "    push ecx\n"
    "    push edx\n"
    "    push esi\n"
    "    push edi\n"
    "    push ebp\n"
    "    sub  esp, 0x18\n"
    "    mov  ebp, eax\n"
    "    mov  edi, esp\n"
    "    mov  esi, 0x4495fc\n"              // G_EYE_COCKPIT instead of the bumper offset
    "    jmp  dword ptr [_g_cam_mode1]\n"
    "_ult_cam_fixup:\n"
    "    pop  eax\n"
    "    push esi\n"
    "    mov  esi, eax\n"
    "    shl  esi, 4\n"
    "    add  esi, eax\n"
    "    shl  esi, 4\n"                     // player * 0x110
    "    mov  dword ptr [esi + 0x4d3a90 + 0x4c], 0\n"     // tilt 0 (bumper -910)
    "    mov  dword ptr [esi + 0x4d3a90 + 0x100], 1\n"    // mode-0 value (bumper 2)
    "    pop  esi\n"
    "    ret\n"
    ".att_syntax\n");
