// NFS2SEA.EXE addresses used by our C++ code. The patch sites themselves are in cockpit.cpp's
// table; a few addresses used only inside one hook stay with that hook.
#ifndef ULT_GAME_H
#define ULT_GAME_H

#include "common.h"

// ---- game functions (Watcom register calling unless noted) ----
#define G_SPRINTF    0x484971u   // cdecl sprintf
#define G_LOADFILE   0x4864d4u   // eax = path, edx = 0 -> eax = data (0 if missing)
#define G_FINDSHAPE  0x481324u   // eax = archive, edx = 4-char name -> eax = shape (0 if none)
#define G_MKTEX      0x4337d0u   // eax = 0, edx = 8-bit shape, ecx = 0x20-byte record -> texture
#define G_ATAN2      0x498750u   // eax = y, edx = x -> eax = angle, 1024 per circle
#define G_RECOLOUR   0x456940u   // car paint: eax car type, edx paint, ebx RGB palette, ecx count
#define G_BORDER     0x47a040u   // HUD: 3dfx mirror border, esi = list out
#define G_FREE       0x482d6cu   // eax = block from G_LOADFILE
#define G_HUD_LAYER2 0x456f20u   // frame layer 2, before the HUD
#define G_CAM_RESUME 0x44b0ceu   // camera switch: where every case handler jumps back to
#define G_CAM_MODE1  0x44d042u   // mode-1 (bumper) camera body, after its eye offset is loaded
#define G_EYE_COCKPIT 0x4495fcu  // (0, 0.3, 0.5) 16.16: the cockpit eye offset
#define G_CAM_BASE   0x4d3a90u   // per-player camera block, stride 0x110

// ---- renderer (THRASH) function pointers, stdcall ----
#define P_LFBWRITE   0x5614c0u   // (x, y, w, h, src): grLfbWriteRegion(back, 565, ..., stride 2w)
#define P_LFBREAD    0x5614c8u   // (x, y, w, h, dst): grLfbReadRegion(back, ..., stride 2w)
#define P_DRAWQUAD   0x5614e8u   // (v0, v1, v2, v3)
#define P_CLIP       0x561504u   // (x, y, w, h)
#define P_SETSTATE   0x561544u   // (state, value)
#define P_TEXMAX     0x56ca74u   // (0) -> top of texture memory

// ---- the game's import address table (kernel32) ----
#define G_IAT_EXITPROCESS       0x4c4458u
#define G_IAT_OUTPUTDEBUGSTRING 0x4c4528u
#define G_IAT_SETFILTER         0x4c4574u
#define G_IAT_GLOBALMEMSTATUS   0x4c450cu   // GlobalMemoryStatus (Windows 11 compatibility, compat.cpp)
#define G_IAT_DISKFREESPACE     0x4c44a8u   // GetDiskFreeSpaceA (Windows 11 compatibility, compat.cpp)
#define G_IAT_CREATEFILE        0x4c4430u   // CreateFileA (debug, Windows 11: file timing, compat.cpp)
#define G_IAT_WRITEFILE         0x4c45b8u   // WriteFile (debug, Windows 11: file timing)
#define G_IAT_READFILE          0x4c4534u   // ReadFile (debug, Windows 11: file timing)
#define G_IAT_OVERLAPPEDRESULT  0x4c44e4u   // GetOverlappedResult (debug, Windows 11: file timing)
#define G_IAT_WAITSINGLE        0x4c45acu   // WaitForSingleObject (Windows 11: exit wait at 0x42ee01, compat.cpp)
#define G_IAT_POSTMESSAGE       0x4c43dcu   // PostMessageA (USER32; debug log of the DirectDraw messages, compat.cpp)
#define G_IAT_TERMINATETHREAD   0x4c457cu   // TerminateThread (Windows NT: does nothing, compat.cpp)
#define G_IAT_SLEEPEX           0x4c4578u   // SleepEx (Windows 11: C runtime window wait at 0x47f089, compat.cpp)
#define G_IAT_LOADLIBRARY       0x4c4518u   // LoadLibraryA (Windows 11: EACSND.DLL -> nfs2snd.dll, compat.cpp)
#define G_IAT_DINPUTCREATE      0x4c461cu   // DirectInputCreateA (DINPUT; Windows 11: nfs2input.dll, SDL gamepads, compat.cpp)
#define G_IAT_KEYBDEVENT        0x4c441cu   // keybd_event (USER32; Windows 11: lock keys left alone, compat.cpp)
#define G_KEY_SCANCODE          0x5613acu   // key-down handler: scan code of the key being handled (compat.cpp)
#define G_GAMETYPE_TEXTS        0x4d05b4u   // front end "game type" choices: text ids, 0 ends the list (compat.cpp)

// ---- data ----
#define G_CUR_TEX    0x4d2cc4u   // texture currently set (ST_TEXTURE)
#define G_TEX_SIZE   0x4d7760u   // converter: texture edge
#define G_TEX_PAL    0x4d801c    // converter: palette (BGRA x 256)
#define G_TEXNEXT    0x56cb18u   // next free texture memory
#define G_SPLIT      0x50ffd8u   // 1 = split screen
#define G_SLOT       0x50ffdcu   // player 1's car slot
#define G_CARTAB     0x510040u   // [slot*64]: car type
#define G_PAINT      0x51004cu   // [slot*64]: paint index
#define G_PATHPFX    0x51126cu   // pointer: data path prefix ("...\GameData\DashHud\pc\")
#define G_TRACK      0x50f580u   // track number for this race (set by 0x44555d before race set-up 0x447630)
#define G_REVERSE    0x50fff8u   // 1 = reverse track
#define G_MIRRORED   0x50fffcu   // mirrored track: swaps cw/cc wheel frames
#define G_CAMCAR0    0x4d3a94u   // player 1's car object
#define G_CAMMODE0   0x4d3a98u   // byte: 0 while player 1's camera is the cockpit (mode 0)
#define G_SPEEDFAC   0x50fdd4u   // speed display factor: 0x23ca5 mph, 0x39999 km/h
#define G_SINTAB     0x4d94d0u   // 257 x 16.16 quarter-wave sine
#define G_NEEDLECOL  0x4d75dcu   // 6 bytes per car type: main RGB, edge RGB
#define G_CLIPSET    0x431f50u   // sets the clip area: stdcall (x0, y0, x1, y1, ?, ?), ret 0x18
#define G_CLIP_TOP   0x4efbc4u   // float: clip area top edge (polygon clipper)
#define G_CLIP_TOP2  0x4efbe0u   // float: the same top edge (clip codes)
#define G_SKYLIM     0x4efbd4u   // float: projection limit used for clip code 0x10 (1.0 in game)
#define G_STR_FMT    0x4cc45cu   // "%sdsh%02d.qfs"
#define G_STR_HDFMT  0x4cc46cu   // "%sdsh%02dhd.fsh"
#define G_STR_DASH   0x4cc454u   // "dash"
#define G_STR_PAL    0x4ca140u   // "!pal"
#define G_STR_BIT1   0x4cc4acu   // "bit1"
#define G_STR_BIT2   0x4cc4b4u   // "bit2"

// car object fields
#define CAR_SPEED    0x2b8       // gauge B input
#define CAR_GEAR     0x2da       // byte: 0 R, 1 N, 2..7 gears 1..6
#define CAR_STEER    0x2e4       // steering angle
#define CAR_SPEC     0x2ec       // car spec; spec+0xf0 = rev range
#define CAR_REV      0x2f0       // gauge A input
#define SPEC_MAXREV  0xf0

#define GAME_U8(a)   (*(volatile unsigned char *)(a))
#define GAME_U16(a)  (*(volatile unsigned short *)(a))
#define GAME_I32(a)  (*(volatile int *)(a))
#define GAME_U32(a)  (*(volatile unsigned int *)(a))
#define GAME_F32(a)  (*(volatile float *)(a))

// ---- calls into the game (gamecall.cpp) ----
// Every game address is called indirectly, so the code stays correct if the DLL is relocated.
extern "C" u32 ult_wcall(u32 fn, u32 eax, u32 edx, u32 ebx, u32 ecx);   // Watcom register call
typedef int (__cdecl *sprintf_t)(char *, const char *, ...);
#define game_sprintf ((sprintf_t)GAME_U32(&g_fn_sprintf))
extern volatile u32 g_fn_sprintf;

static inline u32 game_loadfile(const char *path) { return ult_wcall(G_LOADFILE, (u32)path, 0, 0, 0); }
static inline u8 *game_findshape(u32 arch, const char *name) { return (u8 *)ult_wcall(G_FINDSHAPE, arch, (u32)name, 0, 0); }
static inline void game_mktex(const u8 *shape, u8 *rec) { ult_wcall(G_MKTEX, 0, (u32)shape, 0, (u32)rec); }
static inline int game_atan2(int y, int x) { return (int)ult_wcall(G_ATAN2, (u32)y, (u32)x, 0, 0); }
static inline void game_free(u32 p) { ult_wcall(G_FREE, p, 0, 0, 0); }
static inline void game_recolour(u32 type, u32 paint, u8 *rgb, u32 n) { ult_wcall(G_RECOLOUR, type, paint, (u32)rgb, n); }

typedef u32 (__stdcall *setstate_t)(u32, u32);
typedef u32 (__stdcall *drawquad_t)(void *, void *, void *, void *);
typedef u32 (__stdcall *clip_t)(u32, u32, u32, u32);
typedef u32 (__stdcall *texmax_t)(u32);
typedef u32 (__stdcall *lfb_t)(u32, u32, u32, u32, void *);
#define thrash_setstate ((setstate_t)GAME_U32(P_SETSTATE))
#define thrash_drawquad ((drawquad_t)GAME_U32(P_DRAWQUAD))
#define thrash_clip     ((clip_t)GAME_U32(P_CLIP))
#define thrash_texmax   ((texmax_t)GAME_U32(P_TEXMAX))
#define thrash_lfbread  ((lfb_t)GAME_U32(P_LFBREAD))
#define thrash_lfbwrite ((lfb_t)GAME_U32(P_LFBWRITE))

#endif
