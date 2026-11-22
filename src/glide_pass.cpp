// Pass-through: every Glide function the game looks up is exported here under the same
// decorated name and forwarded unchanged: on Windows 9x to the real 3dfx glide2x.dll in the
// System folder, on Windows NT and later (Windows 11) to our wrapper nfs2glide.dll in the game folder.
//
// Loading rules:
//  - the game loads and frees "glide2x.dll" several times, so on the first Glide call this DLL
//    pins itself (one extra LoadLibrary of itself that is never freed);
//  - the real DLL is loaded once, by full path, and kept.
// Windows 9x can hand back an already loaded module with the same name even when another path
// is asked for. If loading the System DLL returns this DLL, a copy is loaded under another name.
#include "common.h"

enum {
#define GLIDE_FN(name, bytes) IDX_##name,
#include "glide_exports.h"
#undef GLIDE_FN
    GLIDE_COUNT
};

static const char *const g_names[GLIDE_COUNT] = {
#define GLIDE_FN(name, bytes) "_" #name "@" #bytes,
#include "glide_exports.h"
#undef GLIDE_FN
};

static FARPROC g_fn[GLIDE_COUNT];
static u32     g_calls[GLIDE_COUNT];
static HMODULE g_real;
static int     g_state;            // 0 not tried, 1 loaded, 2 failed
static char    g_realpath[MAX_PATH];
#ifdef ULT_DEBUG
static char    g_glide_version[80];
#endif

static HMODULE try_load(const char *path)
{
    HMODULE h = LoadLibraryA(path);
    ult_log("LoadLibrary %s -> %08lx%s", path, (unsigned long)(DWORD_PTR)h,
            h == g_self ? " (this DLL: module name clash)" : "");
    if (h == g_self) { FreeLibrary(h); return NULL; }
    return h;
}

static void load_real(void)
{
    char self[MAX_PATH], copy[MAX_PATH];
    g_state = 2;

    // pin this DLL so the game's FreeLibrary calls never unload it
    if (GetModuleFileNameA(g_self, self, MAX_PATH) && LoadLibraryA(self) == g_self)
        ult_log("pinned %s", self);
    else
        ult_log("pin FAILED");

    ult_crash_install();
#ifdef ULT_DEBUG
    ult_sysinfo_devices();
#endif
    ult_check_exe();
    if (g_exe_ok == 1 && ult_cockpit_apply()) ult_crash_hook_imports();
    else ult_log("cockpit disabled: unsupported exe; Glide passes through unchanged");

    HMODULE h = NULL;
    // Windows NT family (Windows 11): our Glide wrapper, nfs2glide.dll in the game folder.
    // Windows 9x: the System folder's 3dfx Glide, exactly as in Release 1. If the wrapper is
    // missing, the System folder is tried as on Windows 9x.
    if (!(GetVersion() & 0x80000000u)) {
        lstrcpyA(g_realpath, self);
        ult_dir_of(g_realpath);
        lstrcatA(g_realpath, "nfs2glide.dll");
        h = try_load(g_realpath);
    }
    if (!h) {
        GetSystemDirectoryA(g_realpath, MAX_PATH - 16);
        lstrcatA(g_realpath, "\\glide2x.dll");
        h = try_load(g_realpath);
    }
    if (!h) {
        // fallback: copy the System DLL into the game folder under another name
        lstrcpyA(copy, self);
        ult_dir_of(copy);
        lstrcatA(copy, "nfs2g3dx.dll");
        BOOL ok = CopyFileA(g_realpath, copy, FALSE);
        ult_log("copy %s -> %s: %s", g_realpath, copy, ok ? "ok" : "FAILED");
        if (ok && (h = try_load(copy)) != NULL) lstrcpyA(g_realpath, copy);
    }
    if (!h) {
        ult_log("real glide2x.dll NOT loaded; Glide calls return 0");
        return;
    }
    g_real = h;
    g_state = 1;
    int missing = 0;
    for (int i = 0; i < GLIDE_COUNT; i++) {
        g_fn[i] = GetProcAddress(h, g_names[i]);
        if (!g_fn[i]) { missing++; ult_log("  missing in real DLL: %s", g_names[i]); }
    }
    ult_log("real glide2x.dll = %s, %d of %d functions found", g_realpath, GLIDE_COUNT - missing, GLIDE_COUNT);
#ifdef ULT_DEBUG
    if (g_fn[IDX_grGlideGetVersion]) ((void (__stdcall *)(char *))g_fn[IDX_grGlideGetVersion])(g_glide_version);
#endif
}

#ifdef ULT_DEBUG
// grDrawTriangle (12 bytes of arguments): night distance statistics (night.cpp)
#define NIGHT_TRI_0  ((void)0)
#define NIGHT_TRI_4  ((void)0)
#define NIGHT_TRI_8  ((void)0)
#define NIGHT_TRI_12 ult_night_tri(a, b, c)
#define NIGHT_TRI_16 ((void)0)
#define NIGHT_TRI_20 ((void)0)
#define NIGHT_TRI_24 ((void)0)
#define NIGHT_TRI_28 ((void)0)
#define NIGHT_TRI_32 ((void)0)
// after the game's grSstQueryHardware: log the 3dfx card as Glide reports it (sysinfo.cpp)
static void after_query(u32 hwconfig, u32 ok) { ult_sysinfo_glide((const void *)hwconfig, ok, g_glide_version); }
#define CALL_REAL(name, bytes)                                              \
        if (IDX_##name == IDX_grDrawTriangle) NIGHT_TRI_##bytes;          \
        if (IDX_##name == IDX_grBufferSwap) ult_night_frame();             \
        u32 r_ = fp_ ? fp_(PASS_##bytes) : 0;                               \
        if (IDX_##name == IDX_grSstQueryHardware) after_query(FIRST_##bytes, r_); \
        return r_;
#else
#define CALL_REAL(name, bytes)  return fp_ ? fp_(PASS_##bytes) : 0;
#endif

#ifdef ULT_DEBUG
// The game has a second Glide loader (0x4366e0, at start-up from 0x42e7a8): LoadLibrary("glide2x.dll")
// by bare name, eight functions stored at 0x508700..0x50871c (grAlphaBlendFunction, grChromakeyMode,
// grChromakeyValue, grFogColorValue, guFogGenerateExp, grFogTable, grFogMode, grTexClampMode), used for
// per-track fog and render-list states. On Windows 98 their calls never
// reach this DLL. Logged once, at the first grBufferClear (after start-up): which DLL each pointer is in. Reads only.
static void log_second_loader(void)
{
    static const char *const nm[8] = { "grAlphaBlendFunction", "grChromakeyMode", "grChromakeyValue",
        "grFogColorValue", "guFogGenerateExp", "grFogTable", "grFogMode", "grTexClampMode" };
    if (g_exe_ok != 1) return;
    for (int k = 0; k < 8; k++) {
        u32 a = ((volatile u32 *)0x508700)[k];
        MEMORY_BASIC_INFORMATION mi;
        char path[MAX_PATH];
        path[0] = 0;
        if (a && VirtualQuery((void *)a, &mi, sizeof mi) && mi.State == MEM_COMMIT && mi.AllocationBase)
            GetModuleFileNameA((HMODULE)mi.AllocationBase, path, sizeof path);
        ult_log("second Glide loader: %s -> %08lx in %s", nm[k], (unsigned long)a, path[0] ? path : "(no module)");
    }
}
#endif

static FARPROC resolve(int i)
{
    if (!g_state) load_real();
#ifdef ULT_DEBUG
    if (i == IDX_grBufferClear && !g_calls[i]) log_second_loader();
#endif
    u32 n = g_calls[i];
    if (n != 0xFFFFFFFFu) g_calls[i] = n + 1;   // stops at its maximum, so a long session never logs a second "first call"
    if (!n) ult_log("first call %s", g_names[i]);
    if (i == IDX_grGlideShutdown) g_glide_shut = 1;
    return g_fn[i];
}

void ult_glide_report(void)
{
    int used = 0;
    for (int i = 0; i < GLIDE_COUNT; i++)
        if (g_calls[i]) {
            used++;
            ult_log("  calls %-30s %lu%s", g_names[i], (unsigned long)g_calls[i],
                    g_calls[i] == 0xFFFFFFFFu ? " or more" : "");
        }
    ult_log("%d of %d Glide functions called", used, GLIDE_COUNT);
}

// ---- the exports ----
// Arguments are forwarded as 32-bit words: every Glide 2.x argument is 32 bits on the stack
// (floats included), and no function returns a float, so EAX carries every result.
#define ARGS_0  void
#define ARGS_4  u32 a
#define ARGS_8  u32 a, u32 b
#define ARGS_12 u32 a, u32 b, u32 c
#define ARGS_16 u32 a, u32 b, u32 c, u32 d
#define ARGS_20 u32 a, u32 b, u32 c, u32 d, u32 e
#define ARGS_24 u32 a, u32 b, u32 c, u32 d, u32 e, u32 f
#define ARGS_28 u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g
#define ARGS_32 u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h
#define PASS_0
#define PASS_4  a
#define PASS_8  a, b
#define PASS_12 a, b, c
#define PASS_16 a, b, c, d
#define PASS_20 a, b, c, d, e
#define PASS_24 a, b, c, d, e, f
#define PASS_28 a, b, c, d, e, f, g
#define PASS_32 a, b, c, d, e, f, g, h
#define TYPES_0  void
#define TYPES_4  u32
#define TYPES_8  u32, u32
#define TYPES_12 u32, u32, u32
#define TYPES_16 u32, u32, u32, u32
#define TYPES_20 u32, u32, u32, u32, u32
#define TYPES_24 u32, u32, u32, u32, u32, u32
#define TYPES_28 u32, u32, u32, u32, u32, u32, u32
#define TYPES_32 u32, u32, u32, u32, u32, u32, u32, u32
#define FIRST_0  0
#define FIRST_4  a
#define FIRST_8  a
#define FIRST_12 a
#define FIRST_16 a
#define FIRST_20 a
#define FIRST_24 a
#define FIRST_28 a
#define FIRST_32 a

#define GLIDE_FN(name, bytes)                                               \
    extern "C" u32 __stdcall name(ARGS_##bytes)                             \
    {                                                                       \
        typedef u32 (__stdcall *fn_t)(TYPES_##bytes);                       \
        fn_t fp_ = (fn_t)resolve(IDX_##name);                               \
        CALL_REAL(name, bytes)                                              \
    }
#include "glide_exports.h"
#undef GLIDE_FN
