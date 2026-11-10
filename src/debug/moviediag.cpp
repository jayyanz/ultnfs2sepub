// Debug build only: movie diagnostics, for "SHOWDCT: No DCT chunks found!", which ends the game
// when a movie cannot be read (for example a movie file still read-only from the CD).
//
// The game's movie player (0x422830, file name in eax) opens a stream and waits for the first
// chunk (0x422c00 in a loop from 0x4228f6) for up to 2 x [0x4d89e8] ticks of the game's clock
// [0x5615c4], counted from [0x4e9330]. If none comes it calls the game's fatal error routine
// (0x482560, at 0x42293f), which closes the graphics and shows the message, and the game then exits.
// Logged here: each movie started from the attract loop and the car showcase, how many ticks the
// first chunk took, and on failure the wait, the stream and its buffer.
#include "../common.h"
#include "../game.h"

#define G_TICKS       0x5615c4u   // the game's 100 Hz clock
#define G_MOVIE_T0    0x4e9330u   // clock when the first-chunk wait started
#define G_MOVIE_TIME  0x4d89e8u   // ticks per second (the wait is twice this)

volatile u32 g_fn_movie = 0x422830, g_fn_chunk = 0x422c00, g_fn_fatal = 0x482560;
static int g_waiting;             // a movie is waiting for its first chunk

extern "C" void ult_movie_start(const char *name)
{
    char n[64];
    int i = 0;
    if (name) for (; i < 63 && name[i]; i++) n[i] = name[i];
    n[i] = 0;
    g_waiting = 1;
    ult_log("movie: %s (clock %lu)", n, (unsigned long)GAME_U32(G_TICKS));
}

extern "C" void ult_movie_end(u32 r)
{
    ult_log("movie: ended (%lu), clock %lu", (unsigned long)r, (unsigned long)GAME_U32(G_TICKS));
}

extern "C" void ult_movie_chunk(u32 r)
{
    if (!g_waiting || !r) return;
    g_waiting = 0;
    ult_log("movie: first chunk after %ld ticks (limit %lu)%s",
            (long)(GAME_U32(G_TICKS) - GAME_U32(G_MOVIE_T0)), (unsigned long)(2 * GAME_U32(G_MOVIE_TIME)),
            r == 0xffffffffu ? ", end of stream" : "");
}

extern "C" void ult_movie_fatal(u32 stream, u32 buffer, const char *msg)
{
    ult_log("movie: no first chunk after %ld ticks (limit %lu), stream %08lx, buffer %08lx: %s",
            (long)(GAME_U32(G_TICKS) - GAME_U32(G_MOVIE_T0)), (unsigned long)(2 * GAME_U32(G_MOVIE_TIME)),
            (unsigned long)stream, (unsigned long)buffer, msg ? msg : "");
    g_waiting = 0;
}

// "call 0x422830" at the attract loop and car showcase sites: name in eax, registers kept
// "call 0x422c00" in the first-chunk wait: result in eax
// "call 0x482560" at the no-chunk error: message pushed by the caller; ebp the stream, edi the buffer
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_movie_entry\n"
    "_ult_movie_entry:\n"
    "    pushad\n"
    "    push eax\n"
    "    call _ult_movie_start\n"
    "    add esp, 4\n"
    "    popad\n"
    "    call dword ptr [_g_fn_movie]\n"
    "    pushad\n"
    "    push eax\n"
    "    call _ult_movie_end\n"
    "    add esp, 4\n"
    "    popad\n"
    "    ret\n"
    ".globl _ult_movie_chunk_entry\n"
    "_ult_movie_chunk_entry:\n"
    "    call dword ptr [_g_fn_chunk]\n"
    "    pushad\n"
    "    push eax\n"
    "    call _ult_movie_chunk\n"
    "    add esp, 4\n"
    "    popad\n"
    "    ret\n"
    ".globl _ult_movie_fatal_entry\n"
    "_ult_movie_fatal_entry:\n"
    "    pushad\n"
    "    push dword ptr [esp + 36]\n"
    "    push edi\n"
    "    push ebp\n"
    "    call _ult_movie_fatal\n"
    "    add esp, 12\n"
    "    popad\n"
    "    jmp dword ptr [_g_fn_fatal]\n"
    ".att_syntax\n");
