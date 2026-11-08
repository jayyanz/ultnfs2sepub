// Windows NT and later (Windows 11): what the 1997 game gets wrong on a modern PC, fixed by hooking
// a few of the supported exe's imports. Windows 9x is never touched.
//
// Memory and disk: the game adds and compares memory and disk amounts in 32 bits. On Windows 11
// they overflow, giving "Your hard drive has less than 1MB free space" and "INITMEMMAN REQUIRED
// BEFORE INITGRAPHICS" at start-up.
//
// Sound: EA's EACSND.DLL (DirectSound) locks up on Windows 11 when the game stops its sound, so
// LoadLibraryA("eacsnd.dll") loads our nfs2snd.dll (SDL3) instead when it is in the game folder.
// EA's DLL stays in place for Windows 9x.
//
// Threads: the game force-stops a task thread that is already ending by itself (TerminateThread);
// on Windows 11 that can leave Windows' loader lock held, so the next thread never starts and the
// game hangs at a loading screen. Here TerminateThread does nothing (see hook_tt), as in NFSIISE.
//
// Exit: the game waits, with no time limit, for its window thread to release DirectDraw and to
// close the window, and on Windows 11 neither answer comes. Those two waits only (each recognised
// by its return address) are limited to 1 s; the process is ending anyway. Then another DLL's
// process-exit code can hang inside ExitProcess, so the game's ExitProcess ends the process
// directly (TerminateProcess, same exit code), after all of the game's own work is done. A
// backstop ends the process 10 s after the exit began if it is still running.
//
// Fix: the exe's GlobalMemoryStatus and GetDiskFreeSpaceA imports are answered with every amount
// capped at 1 GB, enough for every check in the game and too small to overflow any sum or product
// it makes. Supported exe only (fixed import slots, each checked to hold the expected function).
// Windows 9x: nothing changed. Hooked imports must outlive the game's FreeLibrary of this DLL, so
// the DLL pins itself when it hooks (GetModuleHandleExA, looked up at run time: not on Windows 98).
#include "common.h"
#include "game.h"

#define CAP 0x40000000u   // 1 GB

typedef void (WINAPI *GlobalMemoryStatus_fn)(LPMEMORYSTATUS);
typedef BOOL (WINAPI *GetDiskFreeSpaceA_fn)(LPCSTR, LPDWORD, LPDWORD, LPDWORD, LPDWORD);
static GlobalMemoryStatus_fn g_real_gms;
static GetDiskFreeSpaceA_fn  g_real_gdfs;

static DWORD cap(DWORD v) { return v > CAP ? CAP : v; }

// Display scaling: Windows fixes a window's DPI awareness when the window is created. The game
// creates its window (0x47f7f3, on its window thread) after it has loaded this DLL, so the process
// is made DPI aware here, on the game's first memory check (0x42e8b0, main thread, after our
// DllMain and outside the loader lock). Without it, on a desktop scaled above 100% Windows treats
// the game window as unaware and stretches a smaller image (nfs2glide would see e.g. 1280x720 on a
// 1920x1080 screen at 150%). Per-monitor v2 (Windows 10 1703 and later), else system aware (Vista
// and later); both looked up at run time.
static void make_dpi_aware(void)
{
    HMODULE u = GetModuleHandleA("USER32.DLL");
    typedef BOOL (WINAPI *ctx_fn)(HANDLE);
    typedef BOOL (WINAPI *old_fn)(void);
    ctx_fn ctx = u ? (ctx_fn)GetProcAddress(u, "SetProcessDpiAwarenessContext") : NULL;
    old_fn old = u ? (old_fn)GetProcAddress(u, "SetProcessDPIAware") : NULL;
    if (ctx && ctx((HANDLE)(LONG_PTR)-4)) { ult_log("display scaling: per-monitor DPI aware (real pixels)"); return; }
    if (old && old()) { ult_log("display scaling: system DPI aware (real pixels)"); return; }
    ult_log("display scaling: could not set DPI awareness");
}

static void WINAPI hook_gms(LPMEMORYSTATUS m)
{
    static int first = 1;
    if (first) { first = 0; make_dpi_aware(); }
    g_real_gms(m);
    m->dwTotalPhys = cap(m->dwTotalPhys);         m->dwAvailPhys = cap(m->dwAvailPhys);
    m->dwTotalPageFile = cap(m->dwTotalPageFile); m->dwAvailPageFile = cap(m->dwAvailPageFile);
    m->dwTotalVirtual = cap(m->dwTotalVirtual);   m->dwAvailVirtual = cap(m->dwAvailVirtual);
}

static BOOL WINAPI hook_gdfs(LPCSTR root, LPDWORD spc, LPDWORD bps, LPDWORD freec, LPDWORD totalc)
{
    BOOL ok = g_real_gdfs(root, spc, bps, freec, totalc);
    if (ok && spc && bps) {
        u32 per = (u32)*spc * (u32)*bps;               // bytes per cluster
        if (per) {
            u32 maxc = CAP / per;
            if (freec && *freec > maxc) *freec = maxc;
            if (totalc && *totalc > maxc) *totalc = maxc;
        }
    }
    return ok;
}

typedef HMODULE (WINAPI *LoadLibraryA_fn)(LPCSTR);
static LoadLibraryA_fn g_real_lla;

static HMODULE WINAPI hook_lla(LPCSTR name)
{
    if (name) {
        const char *b = name;
        for (const char *p = name; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
        if (!lstrcmpiA(b, "eacsnd.dll")) {
            char path[MAX_PATH];
            if (GetModuleFileNameA(g_self, path, MAX_PATH - 16)) {
                ult_dir_of(path);
                lstrcatA(path, "nfs2snd.dll");
                if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
                    HMODULE h = g_real_lla(path);
                    ult_log("sound: %s requested, %s -> %08lx", name, path, (unsigned long)(DWORD_PTR)h);
                    if (h) return h;
                } else {
                    ult_log("sound: %s requested, nfs2snd.dll not in the game folder: EA's driver used", name);
                }
            }
        }
    }
    return g_real_lla(name);
}

typedef BOOL (WINAPI *TerminateThread_fn)(HANDLE, DWORD);
static TerminateThread_fn g_real_tt;   /* kept so the slot check has somewhere to store the original */

// The game's only TerminateThread call (0x487fe0) stops a task thread that has already been told
// to quit and is ending by itself. Here the call does nothing and reports failure (the game ignores
// the result and closes the handle), so the thread finishes normally. As NFSIISE does
// (zaps166/NFSIISE, MIT: its TerminateThread wrapper returns false).
static BOOL WINAPI hook_tt(HANDLE h, DWORD code)
{
    (void)h; (void)code;
    ult_log("TerminateThread by the game: thread left running (not killed)");
    return FALSE;
}

#define EXIT_WAIT_RET 0x42ee08u
typedef DWORD (WINAPI *WaitForSingleObject_fn)(HANDLE, DWORD);
static WaitForSingleObject_fn g_real_wfso;

// Backstop: ends the process if it is still running 10 s after the game reached its exit.
// CreateThread, Sleep and TerminateProcess are looked up at run time (Windows 98 import list).
static DWORD WINAPI exit_backstop(LPVOID)
{
    HMODULE k = GetModuleHandleA("KERNEL32.DLL");
    typedef void (WINAPI *Sleep_fn)(DWORD);
    typedef BOOL (WINAPI *TerminateProcess_fn)(HANDLE, UINT);
    Sleep_fn sl = (Sleep_fn)GetProcAddress(k, "Sleep");
    TerminateProcess_fn tp = (TerminateProcess_fn)GetProcAddress(k, "TerminateProcess");
    if (!sl || !tp) return 0;
    sl(10000);
    ult_log("exit: still running 10 s after the game's exit; process ended");
    tp(GetCurrentProcess(), 0);
    return 0;
}

static void arm_exit_backstop(void)
{
    static LONG armed;
    if (InterlockedExchange(&armed, 1)) return;
    typedef HANDLE (WINAPI *CreateThread_fn)(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
    CreateThread_fn ct = (CreateThread_fn)GetProcAddress(GetModuleHandleA("KERNEL32.DLL"), "CreateThread");
    DWORD tid;
    HANDLE t = ct ? ct(NULL, 0, exit_backstop, NULL, 0, &tid) : NULL;
    if (t) CloseHandle(t);
    ult_log("exit: backstop %s (process ended if still running in 10 s)", t ? "armed" : "NOT armed");
}

// Set when the window thread did not answer the DirectDraw release (0x468): the window close
// (0x466) is answered by the same thread, so its wait then ends at once.
static volatile int g_winthread_stuck;

static DWORD WINAPI hook_wfso(HANDLE h, DWORD ms)
{
    if (ms == INFINITE && (u32)__builtin_return_address(0) == EXIT_WAIT_RET) {
        arm_exit_backstop();
        DWORD r = g_real_wfso(h, 1000);
        if (r == WAIT_TIMEOUT) g_winthread_stuck = 1;
        ult_log("exit: DirectDraw release wait %s", r == WAIT_OBJECT_0 ? "answered" : "timed out after 1 s; carrying on");
        return r == WAIT_TIMEOUT ? WAIT_OBJECT_0 : r;
    }
    return g_real_wfso(h, ms);
}

// The game's ExitProcess (Windows NT: ended directly, see the top of the file). The debug build's
// crash handler hooks the same import and hands over here.
typedef VOID (WINAPI *ExitProcess_fn)(UINT);
static ExitProcess_fn g_real_ep;
static int g_nt_exit;             // compat applied (Windows NT, supported exe)

void ult_exit_process(UINT code)
{
    HMODULE k = GetModuleHandleA("KERNEL32.DLL");
    if (g_nt_exit) {
        typedef BOOL (WINAPI *TerminateProcess_fn)(HANDLE, UINT);
        TerminateProcess_fn tp = (TerminateProcess_fn)GetProcAddress(k, "TerminateProcess");
        if (tp) {
            ult_log("exit: process ended directly (code %u); other DLLs' shutdown code skipped", code);
            tp(GetCurrentProcess(), code);
        }
    }
    ExitProcess_fn ep = g_real_ep ? g_real_ep : (ExitProcess_fn)GetProcAddress(k, "ExitProcess");
    ep(code);
}

#ifndef ULT_DEBUG
static VOID WINAPI hook_ep(UINT code) { ult_exit_process(code); }
#endif

// The C runtime's window wait (0x47f089..0x47f0a8): SleepEx(0, 1) through 0x48800c (returning to
// 0x488018), called from 0x47f096 (returning to 0x47f09b). The wrapper pushed ecx and edx before
// the arguments, so the loop's return address is 4 dwords above the first argument: our frame + 24
// (frame + 4 our return address, + 8 and + 12 the arguments, + 16 and + 20 the saved edx and ecx).
#define WINWAIT_SLEEP_RET 0x488018u
#define WINWAIT_LOOP_RET  0x47f09bu
#define G_GAME_HWND       0x561b24u
typedef DWORD (WINAPI *SleepEx_fn)(DWORD, BOOL);
static SleepEx_fn g_real_sleepex;
static int g_winwait_ok;          // the loop's bytes matched at start-up
static DWORD g_winwait_t0, g_winwait_last;

// 0x47f010 also has other callers (0x47f410, 0x4a7dd7, 0x4a7e4b), so each wait is timed on its own:
// a gap of over 1 s between calls starts a new one. The game answers in milliseconds when the
// window thread works, so the limit only acts when it does not.
static DWORD WINAPI hook_sleepex(DWORD ms, BOOL alertable)
{
    if (g_winwait_ok && (u32)__builtin_return_address(0) == WINWAIT_SLEEP_RET &&
        *(volatile u32 *)((char *)__builtin_frame_address(0) + 24) == WINWAIT_LOOP_RET &&
        *(volatile u32 *)G_GAME_HWND) {
        DWORD now = GetTickCount();
        if (!g_winwait_t0 || now - g_winwait_last > 1000) g_winwait_t0 = now;
        g_winwait_last = now;
        if (g_winthread_stuck || now - g_winwait_t0 >= 1000) {
            *(volatile u32 *)G_GAME_HWND = 0;
            g_winwait_t0 = 0;
            ult_log(g_winthread_stuck ? "exit: window close wait (0x466) skipped: the window thread did not answer 0x468"
                                      : "exit: window close wait (0x466) not answered in 1 s; carrying on");
        }
    }
    return g_real_sleepex(ms, alertable);
}

#ifdef ULT_DEBUG
typedef BOOL (WINAPI *PostMessageA_fn)(HWND, UINT, WPARAM, LPARAM);
static PostMessageA_fn g_real_pma;

static BOOL WINAPI hook_pma(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    BOOL r = g_real_pma(w, m, wp, lp);
    if (m == 0x464 || m == 0x468) {
        // looked up at run time: keeps the debug build's imports to the Windows 98 list
        HMODULE u = GetModuleHandleA("USER32.DLL"), k = GetModuleHandleA("KERNEL32.DLL");
        typedef DWORD (WINAPI *gwtp_fn)(HWND, LPDWORD);
        typedef BOOL (WINAPI *isw_fn)(HWND);
        typedef DWORD (WINAPI *dw_fn)(void);
        gwtp_fn gwtp = (gwtp_fn)GetProcAddress(u, "GetWindowThreadProcessId");
        isw_fn isw = (isw_fn)GetProcAddress(u, "IsWindow");
        dw_fn gle = (dw_fn)GetProcAddress(k, "GetLastError"), gct = (dw_fn)GetProcAddress(k, "GetCurrentThreadId");
        DWORD err = (!r && gle) ? gle() : 0, pid = 0;
        DWORD tid = (w && gwtp) ? gwtp(w, &pid) : 0;
        ult_log("PostMessage(%08lx, 0x%x) -> %d (error %lu), window %s, its thread %lu, caller thread %lu",
                (unsigned long)(DWORD_PTR)w, m, r, (unsigned long)err, (isw && isw(w)) ? "valid" : "NOT valid",
                (unsigned long)tid, (unsigned long)(gct ? gct() : 0));
    }
    return r;
}
#endif

static int hook_in(const char *dll, u32 slot, const char *name, void *fn, void **real)
{
    FARPROC want = GetProcAddress(GetModuleHandleA(dll), name);
    if (*(void **)slot == fn) return 1;                // already ours
    if (!want || *(FARPROC *)slot != want) { ult_log("compat: import %s not hooked (unexpected entry)", name); return 0; }
    DWORD old;
    if (!VirtualProtect((void *)slot, 4, PAGE_READWRITE, &old)) return 0;
    *real = (void *)want;
    *(void **)slot = fn;
    VirtualProtect((void *)slot, 4, old, &old);
    return 1;
}

static int hook(u32 slot, const char *name, void *fn, void **real) { return hook_in("KERNEL32.DLL", slot, name, fn, real); }

void ult_compat_apply(void)
{
    static int done;
    if (done || (GetVersion() & 0x80000000u) || g_exe_ok != 1) return;
    done = 1;
    typedef BOOL (WINAPI *GetModuleHandleExA_fn)(DWORD, LPCSTR, HMODULE *);
    GetModuleHandleExA_fn gmhx = (GetModuleHandleExA_fn)GetProcAddress(GetModuleHandleA("KERNEL32.DLL"), "GetModuleHandleExA");
    HMODULE h;
    // GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
    if (!gmhx || !gmhx(0x1 | 0x4, (LPCSTR)(void *)ult_compat_apply, &h)) {
        ult_log("compat: could not pin this DLL; memory and disk fixes not applied");
        return;
    }
    int n = hook(G_IAT_GLOBALMEMSTATUS, "GlobalMemoryStatus", (void *)hook_gms, (void **)&g_real_gms);
    n += hook(G_IAT_DISKFREESPACE, "GetDiskFreeSpaceA", (void *)hook_gdfs, (void **)&g_real_gdfs);
    n += hook(G_IAT_LOADLIBRARY, "LoadLibraryA", (void *)hook_lla, (void **)&g_real_lla);
    n += hook(G_IAT_WAITSINGLE, "WaitForSingleObject", (void *)hook_wfso, (void **)&g_real_wfso);
    n += hook(G_IAT_TERMINATETHREAD, "TerminateThread", (void *)hook_tt, (void **)&g_real_tt);
    // The window-close wait loop at 0x47f089 (33 bytes, ending in the jump back to 0x47f094) must be
    // the supported exe's: checked by its FNV-1a hash rather than a copy of the game's bytes.
    u32 fnv = 0x811c9dc5u;
    for (unsigned i = 0; i < 33; i++)
        fnv = (fnv ^ ((const volatile unsigned char *)0x47f089)[i]) * 0x01000193u;
    g_winwait_ok = fnv == 0xbc5b620du;
    if (!g_winwait_ok) ult_log("compat: window close wait at 0x47f089 not as expected; not limited");
    n += hook(G_IAT_SLEEPEX, "SleepEx", (void *)hook_sleepex, (void **)&g_real_sleepex);
    int total = 6;
#ifndef ULT_DEBUG
    n += hook(G_IAT_EXITPROCESS, "ExitProcess", (void *)hook_ep, (void **)&g_real_ep);
    total++;
#endif
    g_nt_exit = 1;
#ifdef ULT_DEBUG
    if (hook_in("USER32.DLL", G_IAT_POSTMESSAGE, "PostMessageA", (void *)hook_pma, (void **)&g_real_pma))
        ult_log("compat: PostMessageA hooked (debug log of messages 0x464 and 0x468)");
#endif
    ult_log("compat: Windows NT, %d of %d imports hooked (memory and disk space capped at 1 GB; EACSND.DLL -> nfs2snd.dll; exit waits limited; game threads not killed; exit ends the process directly)", n, total);
}
