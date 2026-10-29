// Calls from our C++ code into the game's own functions.
//
// The game was built with Watcom C, whose functions take their first arguments in registers
// (eax, edx, ebx, ecx) and preserve every other register. ult_wcall loads those registers and
// makes the call; it keeps ebx, esi, edi and ebp for our side whatever the callee does.
// The target is always passed as data (an indirect call), never as a fixed rel32 address, so the
// DLL works at any base address.
#include "common.h"
#include "game.h"

volatile u32 g_fn_sprintf = G_SPRINTF;

// u32 ult_wcall(u32 fn, u32 eax, u32 edx, u32 ebx, u32 ecx)   (cdecl)
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_wcall\n"
    "_ult_wcall:\n"
    "    push ebp\n"
    "    push edi\n"
    "    push esi\n"
    "    push ebx\n"
    "    mov  eax, [esp + 16 + 8]\n"
    "    mov  edx, [esp + 16 + 12]\n"
    "    mov  ebx, [esp + 16 + 16]\n"
    "    mov  ecx, [esp + 16 + 20]\n"
    "    call dword ptr [esp + 16 + 4]\n"
    "    pop  ebx\n"
    "    pop  esi\n"
    "    pop  edi\n"
    "    pop  ebp\n"
    "    ret\n"
    ".att_syntax\n");
