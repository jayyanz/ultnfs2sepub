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
// Network: the game's multiplayer choices are modem (Windows TAPI), serial link (COM port) and
// network, which is IPX only (Winsock AF_IPX; Windows 11 has no IPX). None is a modern protocol, so
// the front end's "game type" choice ends after split screen; the connection screens cannot be
// reached. The game's own settings load already starts with one player.
//
// Controllers: DirectInputCreateA goes to nfs2input.dll (SDL3 gamepads) when it is in the game
// folder; otherwise the real DirectInput, as before.
//
// Keyboard and mouse (as SilentPatch NFS90s does for this game; our own code):
// - Lock keys: at start-up the game sets Caps Lock, Num Lock and Scroll Lock with synthetic key
//   presses (keybd_event), which on Windows NT change them for the whole PC. keybd_event does
//   nothing here, so the lock keys stay as the player left them. The game reads keys by scan code,
//   so their state does not affect it.
// - Alt+F4: the game's key-down handler marks every key it translates as handled, so Windows never
//   sees Alt+F4. Alt+F4 now ends the game at once, by the same direct exit as below.
// - Menu stick: the menus move only when a stick is pushed at least half way; now 30%. They also
//   read the stick only every 30 or 40 game ticks, losing quick pushes; now every frame, with a
//   key-style repeat while held.
// - Mouse: the game drops a whole batch of buffered mouse input when DirectInput reports that the
//   buffer overflowed (a success code), which a high polling rate mouse causes every frame, so the
//   menu pointer stutters or stops. Any success code is now accepted.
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

// Controllers: nfs2input.dll is loaded on the game's first DirectInputCreateA (on the game's thread,
// outside DllMain), and the game gets its DirectInput, which adds the SDL gamepads.
typedef HRESULT (WINAPI *DirectInputCreateA_fn)(HINSTANCE, DWORD, void **, void *);
static DirectInputCreateA_fn g_real_dic;

static HRESULT WINAPI hook_dic(HINSTANCE inst, DWORD ver, void **out, void *outer)
{
    static DirectInputCreateA_fn fn;
    static int tried;
    if (!tried) {
        char path[MAX_PATH];
        tried = 1;
        if (GetModuleFileNameA(g_self, path, MAX_PATH - 16)) {
            ult_dir_of(path);
            lstrcatA(path, "nfs2input.dll");
            if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
                HMODULE h = LoadLibraryA(path);
                if (h) fn = (DirectInputCreateA_fn)GetProcAddress(h, "nfs2input_DirectInputCreateA");
                ult_log("controllers: %s -> %s", path, fn ? "SDL gamepads" : "not loaded; DirectInput only");
            } else {
                ult_log("controllers: nfs2input.dll not in the game folder: DirectInput only");
            }
        }
    }
    return (fn ? fn : g_real_dic)(inst, ver, out, outer);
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

// ---- code patches (Windows NT only; each site checked first) ----
static int code_matches(u32 va, const u8 *orig, u32 n)
{
    for (u32 i = 0; i < n; i++) if (((const volatile u8 *)va)[i] != orig[i]) return 0;
    return 1;
}

static int write_code(u32 va, const u8 *bytes, u32 n)
{
    DWORD old;
    if (!VirtualProtect((void *)va, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    ult_memcpy((void *)va, bytes, n);
    VirtualProtect((void *)va, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, n);
    return 1;
}

static int write_call(u32 va, void (*fn)(void))
{
    u8 b[5] = { 0xe8 };
    *(u32 *)(b + 1) = (u32)fn - (va + 5);
    return write_code(va, b, 5);
}

// Lock keys: keybd_event does nothing.
typedef VOID (WINAPI *keybd_event_fn)(BYTE, BYTE, DWORD, ULONG_PTR);
static keybd_event_fn g_real_kbe;
static VOID WINAPI hook_kbe(BYTE vk, BYTE, DWORD flags, ULONG_PTR)
{
#ifdef ULT_DEBUG
    if (!(flags & 2)) ult_log("lock keys: the game's synthetic press of key %02x skipped", vk);   // key down only
#else
    (void)vk; (void)flags;
#endif
}

// Alt+F4: the key-down handler's "handled" return (0x47fde3, "mov eax, 1") becomes a call here.
// The scan code of the key is in [0x5613ac]; F4 is 0x3e.
extern "C" u32 __attribute__((used)) ult_keydown_handled(void)
{
    typedef SHORT (WINAPI *GetKeyState_fn)(int);
    static GetKeyState_fn gks;
    if (!gks) gks = (GetKeyState_fn)GetProcAddress(GetModuleHandleA("USER32.DLL"), "GetKeyState");
    if (GAME_U32(G_KEY_SCANCODE) == 0x3e && gks && gks(VK_MENU) < 0) {
        ult_log("exit: Alt+F4");
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
        ult_dash_summary("quit with Alt+F4");
#endif
        ult_exit_process(0);
    }
    return 1;
}
extern "C" void ult_keydown_entry(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_keydown_entry\n"
    "_ult_keydown_entry:\n"
    "    push ecx\n"
    "    push edx\n"
    "    call _ult_keydown_handled\n"
    "    pop  edx\n"
    "    pop  ecx\n"
    "    ret\n"
    ".att_syntax\n");

// Mouse: after GetDeviceData, "jne" to the error path becomes "js" (0x42065c), and the first
// instruction of the read loop (0x42066d, "mov ebx, ecx; shl ebx, 4") becomes a call here, which
// also clears eax (the loop index) and edx (the button flags), both holding the success code.
extern "C" void ult_mouse_entry(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_mouse_entry\n"
    "_ult_mouse_entry:\n"
    "    mov  ebx, ecx\n"
    "    shl  ebx, 4\n"
    "    xor  eax, eax\n"
    "    xor  edx, edx\n"
    "    ret\n"
    ".att_syntax\n");

// Menu stick: the menus read the joystick only every 30 or 40 game ticks, losing quick pushes. Both
// reads now call here: read every time, a new direction or button counts at once, a held direction
// repeats (400 ms, then every 150 ms).
#define MENU_REPEAT_FIRST_MS 400
#define MENU_REPEAT_MS       150
extern "C" void __cdecl ult_mt_begin3(int what), ult_mt_end(int what);   // menu.cpp: debug timing
extern "C" u32 __attribute__((used)) ult_menu_stick(void)
{
    static u32 last, next;
    static DWORD polled;
    u32 code;
    DWORD now = GetTickCount();
    // the menu loop runs this tens of thousands of times a second (each a joystick read through
    // DirectInput and nfs2input.dll): once per clock tick (about 64 a second) is plenty
    if (now == polled) return 0;
    polled = now;
    ult_mt_begin3(2);
    __asm__ volatile("call *%1" : "=a"(code) : "r"(0x405a50u) : "memory", "cc");
    ult_mt_end(2);
    if (!code) {
#ifdef ULT_DEBUG
        if (last) ult_log("menu stick: released");
#endif
        last = 0;
        return 0;
    }
    if (code != last) {
        last = code;
        next = now + MENU_REPEAT_FIRST_MS;
#ifdef ULT_DEBUG
        ult_log("menu stick: %04x", code);
#endif
        return code;
    }
    bool arrow = code == 0x4800 || code == 0x5000 || code == 0x4b00 || code == 0x4d00;
    if (arrow && (int)(now - next) >= 0) {
        next = now + MENU_REPEAT_MS;
#ifdef ULT_DEBUG
        ult_log("menu stick: %04x (repeat)", code);
#endif
        return code;
    }
    return 0;
}
extern "C" void ult_menu_stick_entry(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_menu_stick_entry\n"
    "_ult_menu_stick_entry:\n"
    "    push ecx\n"
    "    push edx\n"
    "    call _ult_menu_stick\n"
    "    pop  edx\n"
    "    pop  ecx\n"
    "    ret\n"
    ".att_syntax\n");

static int input_fixes(void)
{
    static const u8 altf4_orig[] = { 0xb8, 0x01, 0x00, 0x00, 0x00, 0x5f, 0x5e, 0x5b, 0xc2, 0x18, 0x00 };
    static const u8 mouse_jne[]  = { 0x89, 0xc2, 0x85, 0xc0, 0x0f, 0x85, 0x80, 0x00, 0x00, 0x00 };
    static const u8 mouse_loop[] = { 0x89, 0xcb, 0xc1, 0xe3, 0x04, 0x8b, 0x0c, 0x04 };
    static const u8 js[1] = { 0x88 };
    int n = 0;
    if (code_matches(0x47fde3, altf4_orig, sizeof altf4_orig) && write_call(0x47fde3, ult_keydown_entry)) n++;
    else ult_log("compat: key-down handler not as expected; Alt+F4 left as it was");
    if (code_matches(0x420658, mouse_jne, sizeof mouse_jne) && code_matches(0x42066d, mouse_loop, sizeof mouse_loop)
        && write_code(0x42065d, js, 1) && write_call(0x42066d, ult_mouse_entry)) n++;
    else ult_log("compat: mouse read not as expected; left as it was");
    {
        // Menu stick: left/right (0x405abe, 0x405aca) and up/down (0x405af6, 0x405b02) need the axis,
        // scaled 0..255, at 192 or more or 64 or less (half way); now 166 and 90 (30% each way).
        static const u8 hi_orig[] = { 0x3d, 0xc0, 0x00, 0x00, 0x00, 0x7c, 0x05 };
        static const u8 lo_orig[] = { 0x83, 0xf8, 0x40 };
        static const u8 hi_new[1] = { 166 }, lo_new[1] = { 90 };
        if (code_matches(0x405abe, hi_orig, sizeof hi_orig) && code_matches(0x405aca, lo_orig, sizeof lo_orig)
            && code_matches(0x405af6, hi_orig, sizeof hi_orig) && code_matches(0x405b02, lo_orig, sizeof lo_orig)
            && write_code(0x405abf, hi_new, 1) && write_code(0x405acc, lo_new, 1)
            && write_code(0x405af7, hi_new, 1) && write_code(0x405b04, lo_new, 1)) n++;
        else ult_log("compat: menu stick test not as expected; left as it was");
    }
    {
        // The two menu joystick reads go through ult_menu_stick; each site is checked first.
        static const u8 a_test[] = { 0x8b, 0x15, 0xc4, 0x15, 0x56, 0x00, 0x3b, 0x15, 0xb4, 0xff, 0x4c, 0x00, 0x7e, 0x12 };
        static const u8 a_call[] = { 0xe8, 0x08, 0x01, 0x00, 0x00 };
        static const u8 b_test[] = { 0xa1, 0xc4, 0x15, 0x56, 0x00, 0x3b, 0x05, 0xb4, 0xff, 0x4c, 0x00, 0x7e, 0x14 };
        static const u8 b_call[] = { 0xe8, 0xa2, 0x00, 0x00, 0x00, 0x89, 0xc2 };
        static const u8 a_jmp[] = { 0xeb, 0x19 };               // to 0x405948
        static const u8 b_tail[] = { 0x89, 0xc2, 0xeb, 0x18 };  // mov edx, eax; to 0x4059b0
        if (code_matches(0x405928, a_test, sizeof a_test) && code_matches(0x405943, a_call, sizeof a_call)
            && code_matches(0x40598f, b_test, sizeof b_test) && code_matches(0x4059a9, b_call, sizeof b_call)
            && write_call(0x405928, ult_menu_stick_entry) && write_code(0x40592d, a_jmp, sizeof a_jmp)
            && write_call(0x40598f, ult_menu_stick_entry) && write_code(0x405994, b_tail, sizeof b_tail)) n++;
        else ult_log("compat: menu joystick reads not as expected; left as they were");
    }
    {
        // Force feedback jolts (collisions, landings, gear changes): after each jolt the game holds
        // the next one off for an eighth of the jolt's duration, but it shifts the address of the
        // duration instead of the duration (0x4766b4, mov ecx, edx), so the hold-off lasts for the
        // rest of the race and only the first jolt of a race is ever sent. Now mov ecx, [edx].
        static const u8 jolt_orig[] = { 0x89, 0xd1, 0x6a, 0x00, 0xc1, 0xf9, 0x03 };
        static const u8 jolt_new[] = { 0x8b, 0x0a };
        if (code_matches(0x4766b4, jolt_orig, sizeof jolt_orig) && write_code(0x4766b4, jolt_new, sizeof jolt_new)) n++;
        else ult_log("compat: force jolt hold-off not as expected; left as it was");
    }
    if (hook_in("USER32.DLL", G_IAT_KEYBDEVENT, "keybd_event", (void *)hook_kbe, (void **)&g_real_kbe)) n++;
    if (hook_in("DINPUT.DLL", G_IAT_DINPUTCREATE, "DirectInputCreateA", (void *)hook_dic, (void **)&g_real_dic)) n++;
    return n;
}

// "Game type" choices: one player, split screen, modem, serial link, network (text ids 0x11 to 0x15).
static int hide_network(void)
{
    static const unsigned short want[6] = { 0x11, 0x12, 0x13, 0x14, 0x15, 0 };
    volatile unsigned short *t = (volatile unsigned short *)G_GAMETYPE_TEXTS;
    for (int i = 0; i < 6; i++)
        if (t[i] != want[i]) { ult_log("compat: game type choices not as expected; network options left in"); return 0; }
    DWORD old;
    if (!VirtualProtect((void *)&t[2], 2, PAGE_READWRITE, &old)) return 0;
    t[2] = 0;
    VirtualProtect((void *)&t[2], 2, old, &old);
    return 1;
}

#ifdef ULT_DEBUG
// ---- debug: file timing (jayyanz, 26 Nov 2026: race loading got slow) ----
// Every file the game opens, and the time it spends opening, reading and waiting for reads, is added up
// per file; ult_io_report logs the totals since the last report (at each race's first frame) with the
// slowest files, so a slow load shows whether the time went to file reads (a slow drive) or elsewhere.
enum { IO_NAMES = 96, IO_HANDLES = 64 };
struct IoName { char name[64]; u32 opens, reads, bytes, ms, writes, wbytes, wms; };
static IoName g_io[IO_NAMES];
static int g_nio;
static HANDLE g_ioh[IO_HANDLES]; static int g_ioi[IO_HANDLES];
static u32 g_io_write_ms, g_io_wbytes, g_io_writes;
static u32 g_io_t0, g_io_open_ms, g_io_read_ms, g_io_wait_ms, g_io_bytes, g_io_reads;
static volatile long g_io_lock; static int g_io_cs_ok;   // a spin lock (no new imports: the Windows 98 guard)
static void io_lock(void) { while (__sync_lock_test_and_set(&g_io_lock, 1)) { } }
static void io_unlock(void) { __sync_lock_release(&g_io_lock); }
static HANDLE (WINAPI *g_real_cfa)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static BOOL (WINAPI *g_real_rf)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
static BOOL (WINAPI *g_real_wf)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
static BOOL (WINAPI *g_real_gor)(HANDLE, LPOVERLAPPED, LPDWORD, BOOL);

static int io_slot(HANDLE h)
{
    for (int i = 0; i < IO_HANDLES; i++) if (g_ioh[i] == h) return g_ioi[i];
    return -1;
}

static HANDLE WINAPI hook_cfa(LPCSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD fl, HANDLE tmpl)
{
    DWORD t = GetTickCount();
    HANDLE h = g_real_cfa(name, acc, share, sa, disp, fl, tmpl);
    DWORD dt = GetTickCount() - t;
    if (!g_io_cs_ok || !name) return h;
    io_lock();
    g_io_open_ms += dt;
    const char *b = name;                               // the file name without its folder
    for (const char *q = name; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1;
    int k = -1;
    for (int i = 0; i < g_nio; i++) {
        const char *x = g_io[i].name, *y = b;
        while (*x && (*x | 32) == (*y | 32)) { x++; y++; }
        if (!*x && !*y) { k = i; break; }
    }
    if (k < 0 && g_nio < IO_NAMES) {
        k = g_nio++;
        int n = 0;
        while (b[n] && n < 63) { g_io[k].name[n] = b[n]; n++; }
        g_io[k].name[n] = 0;
    }
    if (k >= 0) {
        g_io[k].opens++; g_io[k].ms += dt;
        if (h != INVALID_HANDLE_VALUE) {
            static int next;
            int s = -1;
            for (int i = 0; i < IO_HANDLES; i++) if (g_ioh[i] == h) s = i;
            if (s < 0) { s = next; next = (next + 1) % IO_HANDLES; }
            g_ioh[s] = h; g_ioi[s] = k;
        }
    }
    io_unlock();
    return h;
}

static void io_add(HANDLE h, DWORD dt, DWORD bytes, int wait)
{
    if (!g_io_cs_ok) return;
    io_lock();
    if (wait) g_io_wait_ms += dt; else { g_io_read_ms += dt; g_io_reads++; }
    g_io_bytes += bytes;
    int k = io_slot(h);
    if (k >= 0) { g_io[k].ms += dt; g_io[k].bytes += bytes; if (!wait) g_io[k].reads++; }
    io_unlock();
}

static BOOL WINAPI hook_rf(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov)
{
    DWORD t = GetTickCount();
    BOOL r = g_real_rf(h, buf, n, got, ov);
    io_add(h, GetTickCount() - t, r && got && !ov ? *got : 0, 0);
    return r;
}

static BOOL WINAPI hook_wf(HANDLE h, LPCVOID buf, DWORD n, LPDWORD put, LPOVERLAPPED ov)
{
    DWORD t = GetTickCount();
    BOOL r = g_real_wf(h, buf, n, put, ov);
    DWORD dt = GetTickCount() - t;
    if (g_io_cs_ok) {
        io_lock();
        g_io_write_ms += dt; g_io_wbytes += n; g_io_writes++;
        int k = io_slot(h);
        if (k >= 0) { g_io[k].wms += dt; g_io[k].wbytes += n; g_io[k].writes++; }
        io_unlock();
    }
    return r;
}

static BOOL WINAPI hook_gor(HANDLE h, LPOVERLAPPED ov, LPDWORD got, BOOL wait)
{
    DWORD t = GetTickCount();
    BOOL r = g_real_gor(h, ov, got, wait);
    io_add(h, GetTickCount() - t, r && got ? *got : 0, 1);
    return r;
}

extern "C" void ult_io_report(const char *what)
{
    if (!g_io_cs_ok) return;
    io_lock();
    DWORD span = g_io_t0 ? GetTickCount() - g_io_t0 : 0;
    ult_log("files, %s: %lu ms since the last report (menus included); opening %lu ms, reading %lu ms (%lu reads), waiting for reads %lu ms; %lu KB; writing %lu ms (%lu writes, %lu KB)",
            what, (unsigned long)span, (unsigned long)g_io_open_ms, (unsigned long)g_io_read_ms, (unsigned long)g_io_reads,
            (unsigned long)g_io_wait_ms, (unsigned long)(g_io_bytes / 1024), (unsigned long)g_io_write_ms,
            (unsigned long)g_io_writes, (unsigned long)(g_io_wbytes / 1024));
    for (int n = 0; n < 6; n++) {                       // the slowest files
        int best = -1;
        for (int i = 0; i < g_nio; i++)               // by time, then by bytes moved
            if ((g_io[i].bytes || g_io[i].wbytes) && (best < 0 || g_io[i].ms + g_io[i].wms > g_io[best].ms + g_io[best].wms ||
                (g_io[i].ms + g_io[i].wms == g_io[best].ms + g_io[best].wms && g_io[i].bytes + g_io[i].wbytes > g_io[best].bytes + g_io[best].wbytes))) best = i;
        if (best < 0) break;
        ult_log("  %s: opened %lu times; reading %lu ms (%lu reads, %lu KB); writing %lu ms (%lu writes, %lu KB)", g_io[best].name,
                (unsigned long)g_io[best].opens, (unsigned long)g_io[best].ms, (unsigned long)g_io[best].reads,
                (unsigned long)(g_io[best].bytes / 1024), (unsigned long)g_io[best].wms, (unsigned long)g_io[best].writes,
                (unsigned long)(g_io[best].wbytes / 1024));
        g_io[best].ms = 0; g_io[best].wms = 0; g_io[best].bytes = g_io[best].wbytes = 0;
    }
    for (int i = 0; i < g_nio; i++) { g_io[i].ms = g_io[i].wms = 0; g_io[i].opens = g_io[i].reads = g_io[i].bytes = g_io[i].writes = g_io[i].wbytes = 0; }
    g_io_t0 = GetTickCount(); g_io_open_ms = g_io_read_ms = g_io_wait_ms = g_io_bytes = g_io_reads = 0;
    g_io_write_ms = g_io_wbytes = g_io_writes = 0;
    io_unlock();
}

static int io_hooks(void)
{
    g_io_t0 = GetTickCount(); g_io_cs_ok = 1;
    int n = hook(G_IAT_CREATEFILE, "CreateFileA", (void *)hook_cfa, (void **)&g_real_cfa);
    n += hook(G_IAT_READFILE, "ReadFile", (void *)hook_rf, (void **)&g_real_rf);
    n += hook(G_IAT_OVERLAPPEDRESULT, "GetOverlappedResult", (void *)hook_gor, (void **)&g_real_gor);
    n += hook(G_IAT_WRITEFILE, "WriteFile", (void *)hook_wf, (void **)&g_real_wf);
    return n;
}
#else
extern "C" void ult_io_report(const char *) {}
#endif

int ult_wide_apply(void);   // wide.cpp
int ult_wide_fx_apply(void);   // wide.cpp
int ult_world_apply(void);  // world.cpp: edge tests widened to the picture shown
int ult_menu_apply(void);   // menu.cpp: the options menu (Release 9)
int ult_ckview_apply(void); // ckview.cpp: both cockpit views in the camera cycle (Release 9)
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
int ult_world_measure_apply(void);  // debug/worldmeasure.cpp (measurement)
#endif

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
    ult_log("compat: widescreen, %d of 13 view and horizon calls hooked (Hor+ through nfs2glide.dll)", ult_wide_apply());
    ult_log("compat: widescreen, %d of 8 wheel and effect sprite calls hooked (kept at their shape)", ult_wide_fx_apply());
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
    ult_world_measure_apply();   // first: world.cpp chains its block renderer entry onto the measurement's
#endif
    ult_world_apply();
    ult_menu_apply();
    ult_ckview_apply();
    ult_log("compat: %d of 7 input fixes (Alt+F4 quits; lock keys left alone; mouse buffer overflow accepted; menu stick at 30%%; menu stick read every frame; force jolt hold-off; SDL gamepads through nfs2input.dll)", input_fixes());
    if (hide_network()) ult_log("compat: modem, serial link and network hidden from the game type choices (no IPX on Windows NT)");
#ifdef ULT_DEBUG
    if (hook_in("USER32.DLL", G_IAT_POSTMESSAGE, "PostMessageA", (void *)hook_pma, (void **)&g_real_pma))
        ult_log("compat: PostMessageA hooked (debug log of messages 0x464 and 0x468)");
    ult_log("compat: %d of 4 file imports timed (debug)", io_hooks());
#endif
    ult_log("compat: Windows NT, %d of %d imports hooked (memory and disk space capped at 1 GB; EACSND.DLL -> nfs2snd.dll; exit waits limited; game threads not killed; exit ends the process directly)", n, total);
}
