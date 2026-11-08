// Crash reports (debug build): ultnfs2se_crash.txt in the logs folder in the game folder.
//
// Two kinds of failure are reported:
//  1. An exception (for example an invalid memory access): our unhandled-exception filter writes the
//     report, then passes the exception on to the filter the game had installed (Watcom runtime).
//  2. The game ending itself without shutting Glide down first (its own fatal errors, such as
//     "out of memory", exit silently with no Windows error): the game's ExitProcess import is
//     hooked, and an exit before grGlideShutdown is reported with its caller and stack.
// The game's own debug messages (its OutputDebugStringA import) and our log lines are kept in a
// ring of the last lines, which goes into every report.
//
// A deliberate test crash: with ultnfs2se_testcrash.txt in
// the game folder, the first cockpit frame of each race writes to address 0 inside our code.
#include "common.h"
#include "game.h"
#include <stdarg.h>

#ifdef ULT_DEBUG

#define RING_LINES 40
#define RING_LEN   160
static char g_ring[RING_LINES][RING_LEN];
static int  g_ring_next;
volatile const char *g_where;              // our routine running now (0: game code)
int g_glide_shut;                           // grGlideShutdown seen
static LPTOP_LEVEL_EXCEPTION_FILTER g_prev_filter;
static int g_in_report;
static int g_reported;                      // one exception report per launch
static char g_rep[16384];
static int  g_rep_len;
typedef VOID (WINAPI *exitprocess_t)(UINT);
typedef VOID (WINAPI *ods_t)(LPCSTR);
typedef LPTOP_LEVEL_EXCEPTION_FILTER (WINAPI *setfilter_t)(LPTOP_LEVEL_EXCEPTION_FILTER);
static exitprocess_t g_real_exit;
static ods_t g_real_ods;
static setfilter_t g_real_setfilter;

extern "C" void ult_ring_add(const char *s)
{
    char *d = g_ring[g_ring_next];
    int i = 0;
    for (; s[i] && i < RING_LEN - 1; i++) d[i] = (s[i] == '\r' || s[i] == '\n') ? ' ' : s[i];
    d[i] = 0;
    g_ring_next = (g_ring_next + 1) % RING_LINES;
}

static void out(const char *fmt, ...)
{
    va_list ap;
    if (g_rep_len > (int)sizeof g_rep - 1200) return;
    va_start(ap, fmt);
    g_rep_len += wvsprintfA(g_rep + g_rep_len, fmt, ap);
    va_end(ap);
}

// module containing an address: "NFS2SEA.EXE+0x2b4c1", or "" if none
static void where_is(u32 a, char *buf, int n)
{
    MEMORY_BASIC_INFORMATION mi;
    char path[MAX_PATH];
    buf[0] = 0;
    if (!VirtualQuery((void *)a, &mi, sizeof mi) || mi.State != MEM_COMMIT || !mi.AllocationBase) return;
    if (!GetModuleFileNameA((HMODULE)mi.AllocationBase, path, sizeof path)) return;
    const char *f = path;
    for (const char *p = path; *p; p++) if (*p == '\\' || *p == '/') f = p + 1;
    if (lstrlenA(f) > n - 16) return;
    wsprintfA(buf, "%s+0x%lx", f, (unsigned long)(a - (u32)mi.AllocationBase));
}

static int readable(u32 a, u32 n)
{
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery((void *)a, &mi, sizeof mi) || mi.State != MEM_COMMIT) return 0;
    if (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return 0;
    return a + n <= (u32)mi.BaseAddress + mi.RegionSize;
}

void ult_dash_report(char *buf, int n);       // dash.cpp: cockpit state

static void report_head(const char *kind)
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    DWORD v = GetVersion();
    g_rep_len = 0;
    out("==== %s, %04d-%02d-%02d %02d:%02d:%02d ====\r\n", kind, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (v & 0x80000000)
        out("build: %s; Windows %lu.%lu 9x; exe %s\r\n", ULT_VERSION, (unsigned long)(v & 0xff), (unsigned long)((v >> 8) & 0xff),
            g_exe_ok == 1 ? "NFS2SEA.EXE (supported)" : "not the supported exe");
    else {
        // Windows NT tells a program with no manifest (the game) version 6.2 whatever it is. The real
        // version is in the shared user data page every NT process has at 0x7ffe0000 (major at +0x26c,
        // minor at +0x270, build at +0x260, filled from Windows 10 on; 0 before). No import needed.
        u32 maj = *(volatile u32 *)0x7ffe026cu, mnr = *(volatile u32 *)0x7ffe0270u, bld = *(volatile u32 *)0x7ffe0260u;
        if (maj >= 10 && bld)
            out("build: %s; Windows %s (NT %lu.%lu build %lu; the game is told %lu.%lu); exe %s\r\n", ULT_VERSION,
                bld >= 22000 ? "11" : "10", (unsigned long)maj, (unsigned long)mnr, (unsigned long)bld,
                (unsigned long)(v & 0xff), (unsigned long)((v >> 8) & 0xff),
                g_exe_ok == 1 ? "NFS2SEA.EXE (supported)" : "not the supported exe");
        else
            out("build: %s; Windows %lu.%lu NT; exe %s\r\n", ULT_VERSION, (unsigned long)(v & 0xff), (unsigned long)((v >> 8) & 0xff),
                g_exe_ok == 1 ? "NFS2SEA.EXE (supported)" : "not the supported exe");
    }
    char m[96];
    where_is((u32)g_self, m, sizeof m);
    out("our DLL at %08lx; in our code: %s\r\n", (unsigned long)(u32)g_self, g_where ? (const char *)g_where : "no (game or driver code)");
    char d[400];
    ult_dash_report(d, sizeof d);
    out("cockpit: %s\r\n", d);
}

static void report_stack(u32 esp)
{
    out("stack from %08lx (values pointing into code are marked):\r\n", (unsigned long)esp);
    for (int i = 0; i < 64; i++) {
        u32 a = esp + i * 4;
        if (!readable(a, 4)) { out("  (unreadable)\r\n"); break; }
        u32 v = *(u32 *)a;
        char m[96];
        where_is(v, m, sizeof m);
        if (m[0] || (i < 16)) out("  [esp+%02x] %08lx %s\r\n", i * 4, (unsigned long)v, m);
    }
}

static void report_tail(void)
{
    out("last lines (oldest first):\r\n");
    for (int i = 0; i < RING_LINES; i++) {
        const char *s = g_ring[(g_ring_next + i) % RING_LINES];
        if (s[0]) out("  %s\r\n", s);
    }
    out("\r\n");
    char path[MAX_PATH];
    if (g_logdir[0]) lstrcpyA(path, g_logdir);
    else { GetModuleFileNameA(g_self, path, MAX_PATH - 32); ult_dir_of(path); }
    lstrcatA(path, "ultnfs2se_crash.txt");
    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD w;
        SetFilePointer(h, 0, NULL, FILE_END);
        WriteFile(h, g_rep, (DWORD)g_rep_len, &w, NULL);
        CloseHandle(h);
    }
}

static const char *exc_name(DWORD c)
{
    switch (c) {
    case EXCEPTION_ACCESS_VIOLATION: return "access violation";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer divide by zero";
    case EXCEPTION_INT_OVERFLOW: return "integer overflow";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
    case EXCEPTION_PRIV_INSTRUCTION: return "privileged instruction";
    case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "float divide by zero";
    case EXCEPTION_FLT_INVALID_OPERATION: return "float invalid operation";
    case EXCEPTION_FLT_OVERFLOW: return "float overflow";
    case EXCEPTION_FLT_STACK_CHECK: return "float stack check";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "array bounds exceeded";
    case EXCEPTION_BREAKPOINT: return "breakpoint";
    }
    return "exception";
}

static LONG WINAPI crash_filter(EXCEPTION_POINTERS *ep)
{
    if (!g_in_report && !g_reported) {
        g_in_report = 1;
        g_reported = 1;
        EXCEPTION_RECORD *er = ep->ExceptionRecord;
        CONTEXT *c = ep->ContextRecord;
        report_head("CRASH");
        char m[96];
        where_is((u32)er->ExceptionAddress, m, sizeof m);
        out("%s (%08lx) at %08lx %s\r\n", exc_name(er->ExceptionCode), (unsigned long)er->ExceptionCode,
            (unsigned long)(u32)er->ExceptionAddress, m[0] ? m : "(no module)");
        // Windows 9x gives "reading ffffffff" for every access violation (seen in 86Box with the
        // test crash, which writes to 0), so say so instead of printing a wrong address
        if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2
            && er->ExceptionInformation[0] == 0 && er->ExceptionInformation[1] == 0xffffffff
            && (GetVersion() & 0x80000000))
            out("  read or write address not reported by Windows 9x (decode the code bytes below)\r\n");
        else if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
            out("  %s address %08lx\r\n", er->ExceptionInformation[0] ? "writing" : "reading", (unsigned long)er->ExceptionInformation[1]);
        out("eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx eflags %08lx\r\n",
            (unsigned long)c->Eax, (unsigned long)c->Ebx, (unsigned long)c->Ecx, (unsigned long)c->Edx, (unsigned long)c->Esi,
            (unsigned long)c->Edi, (unsigned long)c->Ebp, (unsigned long)c->Esp, (unsigned long)c->EFlags);
        if (readable(c->Eip, 16)) {
            const u8 *p = (const u8 *)c->Eip;
            out("code at eip: %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\r\n",
                p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11]);
        }
        report_stack(c->Esp);
        report_tail();
        ult_log("crash report written (%s at %08lx)", exc_name(er->ExceptionCode), (unsigned long)(u32)er->ExceptionAddress);
        g_in_report = 0;
    }
    return g_prev_filter ? g_prev_filter(ep) : EXCEPTION_CONTINUE_SEARCH;
}

// ---- hooks on the game's imports (installed by cockpit.cpp for the supported exe) ----
static VOID WINAPI hook_exit(UINT code)
{
    u32 caller = (u32)__builtin_return_address(0);
    if (g_reported) {
        // the game's own exception filter ends the process after a crash; the crash report
        // already has everything, so a second block would only repeat it
        out("game exit after the crash above: ExitProcess(%ld) from %08lx\r\n\r\n", (long)code, (unsigned long)caller);
        ult_log("game exit after crash: code %ld from %08lx", (long)code, (unsigned long)caller);
    } else if (!g_glide_shut && !g_in_report) {
        g_in_report = 1;
        u32 esp;
        __asm__ volatile ("movl %%esp, %0" : "=r"(esp));
        report_head("GAME EXIT WITHOUT GLIDE SHUTDOWN (the game ended itself, for example a fatal error such as running out of memory; every normal quit, including from the in-race menu, shuts Glide down first)");
        char m[96];
        where_is(caller, m, sizeof m);
        out("ExitProcess(%lu) called from %08lx %s\r\n", (unsigned long)code, (unsigned long)caller, m);
        report_stack(esp);
        report_tail();
        ult_log("game exit without Glide shutdown: code %lu from %08lx; crash report written", (unsigned long)code, (unsigned long)caller);
    } else ult_log("game exit: code %lu", (unsigned long)code);
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
    // what this session raced, and how it ended (for testing)
    ult_dash_summary(g_reported ? "ended by a crash (report in ultnfs2se_crash.txt)"
                     : (!g_glide_shut ? "ended by the game itself without a Glide shutdown (report written)" : 0));
#endif
    (void)g_real_exit;
    ult_exit_process(code);        // Windows NT: ends the process directly (compat.cpp)
}

static VOID WINAPI hook_ods(LPCSTR s)
{
    if (s) ult_ring_add(s);
    g_real_ods(s);
}

static LPTOP_LEVEL_EXCEPTION_FILTER WINAPI hook_setfilter(LPTOP_LEVEL_EXCEPTION_FILTER f)
{
    LPTOP_LEVEL_EXCEPTION_FILTER old = g_prev_filter;
    g_prev_filter = f;                       // the game's filter runs after ours
    ult_log("game set its exception filter %08lx (kept behind ours)", (unsigned long)(u32)f);
    return old;
}

// replace one import address table entry, checking it holds the expected function
static int iat_hook(u32 slot, const char *name, void *fn, void **real)
{
    HMODULE k = GetModuleHandleA("KERNEL32.DLL");
    FARPROC want = GetProcAddress(k, name);
    if (*(FARPROC *)slot != want) { ult_log("crash handler: import %s not hooked (unexpected entry)", name); return 0; }
    *real = (void *)want;
    DWORD old;
    if (!VirtualProtect((void *)slot, 4, PAGE_READWRITE, &old)) return 0;
    *(void **)slot = fn;
    VirtualProtect((void *)slot, 4, old, &old);
    return 1;
}

void ult_crash_install(void)
{
    static int done;
    if (done) return;
    done = 1;
    g_prev_filter = SetUnhandledExceptionFilter(crash_filter);
    ult_log("crash handler installed (previous filter %08lx)", (unsigned long)(u32)g_prev_filter);
}

void ult_crash_hook_imports(void)
{
    int n = 0;
    n += iat_hook(G_IAT_EXITPROCESS, "ExitProcess", (void *)hook_exit, (void **)&g_real_exit);
    n += iat_hook(G_IAT_OUTPUTDEBUGSTRING, "OutputDebugStringA", (void *)hook_ods, (void **)&g_real_ods);
    n += iat_hook(G_IAT_SETFILTER, "SetUnhandledExceptionFilter", (void *)hook_setfilter, (void **)&g_real_setfilter);
    ult_log("crash handler: %d of 3 game imports hooked", n);
}

#else
extern "C" void ult_ring_add(const char *) {}
volatile const char *g_where;
int g_glide_shut;
void ult_crash_install(void) {}
void ult_crash_hook_imports(void) {}
#endif
