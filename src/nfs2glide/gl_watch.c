/*
 * nfs2glide.dll (ultnfs2se) - stall watchdog, debug build only. Ported from jayyanz's
 * ultnbalive98 glide2x_log (v3): once the game is swapping, a background thread watches for
 * gaps of more than STALL_MS with no Glide calls. During a gap it samples every thread in the
 * process at a few points: suspends each briefly, copies its registers and the top of its stack,
 * resumes it, then logs eip and the likely return addresses (module+offset; plain addresses for
 * the exe), the thread's priority and the CPU time it used since the stall began (spinning or
 * waiting). Nothing that takes a lock is done while a thread is suspended.
 */
#include "gl_internal.h"
#if NFS2_DEBUG
#include <tlhelp32.h>

#define STALL_MS 1000
#define STACK_DWORDS 512
#define MAX_THREADS 128
static const double k_points[] = { 1000, 3000, 6000, 12000, 25000 };
#define N_POINTS 5

volatile LONG g_watch_last_call, g_watch_swap_tid;
static volatile LONG g_started, g_stop;
static DWORD g_wtid;
static HANDLE g_wthread;

typedef struct {
    DWORD tid; int ok, prio; uint32_t start;
    ULONGLONG cpu0, cpu;
    CONTEXT ctx; SIZE_T nstk; uint32_t stk[STACK_DWORDS];
} Sample;
static Sample g_s[MAX_THREADS];
static int g_n;

typedef LONG (WINAPI *NtQIT_fn)(HANDLE, int, PVOID, ULONG, PULONG);
static NtQIT_fn p_ntqit;

static int describe(uint32_t a, char *out, int cap)
{
    HMODULE m = NULL;
    char path[MAX_PATH], *b;
    if (a < 0x10000) return _snprintf(out, cap, "0x%08lx", (unsigned long)a);
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)(uintptr_t)a, &m) || !m)
        return _snprintf(out, cap, "0x%08lx(?)", (unsigned long)a);
    GetModuleFileNameA(m, path, sizeof path);
    b = strrchr(path, '\\'); b = b ? b + 1 : path;
    if ((uintptr_t)m == 0x400000) return _snprintf(out, cap, "%s!0x%08lx", b, (unsigned long)a);
    return _snprintf(out, cap, "%s+0x%lx", b, (unsigned long)(a - (uint32_t)(uintptr_t)m));
}

static int is_exec(uint32_t a)
{
    MEMORY_BASIC_INFORMATION mi;
    if (a < 0x10000 || !VirtualQuery((LPCVOID)(uintptr_t)a, &mi, sizeof mi)) return 0;
    if (mi.State != MEM_COMMIT || mi.Type != MEM_IMAGE) return 0;
    return (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

static int after_call(uint32_t a)
{
    const unsigned char *p = (const unsigned char *)(uintptr_t)a;
    if (!is_exec(a - 7)) return 0;
    if (p[-5] == 0xE8) return 1;
    if (p[-2] == 0xFF && (p[-1] & 0x38) == 0x10) return 1;
    if (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10) return 1;
    if (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10) return 1;
    if (p[-7] == 0xFF && (p[-6] & 0x38) == 0x10) return 1;
    if (p[-7] == 0x2E && p[-6] == 0xFF) return 1;
    return 0;
}

static ULONGLONG cpu_of(HANDLE h)
{
    FILETIME c, e, k, u;
    if (!GetThreadTimes(h, &c, &e, &k, &u)) return 0;
    return ((ULONGLONG)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((ULONGLONG)u.dwHighDateTime << 32 | u.dwLowDateTime);
}

static void list_threads(void)
{
    DWORD pid = GetCurrentProcessId();
    THREADENTRY32 te;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    g_n = 0;
    if (snap == INVALID_HANDLE_VALUE) return;
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != g_wtid && g_n < MAX_THREADS) {
                HANDLE h = OpenThread(THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
                g_s[g_n].tid = te.th32ThreadID;
                g_s[g_n].cpu0 = h ? cpu_of(h) : 0;
                if (h) CloseHandle(h);
                g_n++;
            }
            te.dwSize = sizeof te;
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
}

static void sample(Sample *s)
{
    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, s->tid);
    s->ok = 0; s->nstk = 0; s->prio = 99; s->start = 0; s->cpu = 0;
    if (!h) return;
    s->prio = GetThreadPriority(h);
    s->cpu = cpu_of(h);
    if (p_ntqit) { ULONG r; uint32_t sa = 0; if (p_ntqit(h, 9, &sa, sizeof sa, &r) == 0) s->start = sa; }
    memset(&s->ctx, 0, sizeof s->ctx);
    s->ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    if (SuspendThread(h) != (DWORD)-1) {
        if (GetThreadContext(h, &s->ctx)) {
            MEMORY_BASIC_INFORMATION mi;
            SIZE_T want = sizeof s->stk, got = 0;
            s->ok = 1;
            if (VirtualQuery((LPCVOID)(uintptr_t)s->ctx.Esp, &mi, sizeof mi)) {
                SIZE_T avail = (SIZE_T)((char *)mi.BaseAddress + mi.RegionSize - (char *)(uintptr_t)s->ctx.Esp);
                if (avail < want) want = avail;
                if (ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(uintptr_t)s->ctx.Esp, s->stk, want, &got))
                    s->nstk = got / 4;
            }
        }
        ResumeThread(h);
    }
    CloseHandle(h);
}

static void log_sample(double stalled, const Sample *s)
{
    char line[3200];
    int len = 0, found = 0;
    SIZE_T i;
    len += _snprintf(line, sizeof line, "STALL %6.0f ms tid %5lu%s prio %d cpu %.0f ms start ", stalled,
                     s->tid, (LONG)s->tid == g_watch_swap_tid ? " [RENDER]" : "", s->prio,
                     s->cpu >= s->cpu0 ? (s->cpu - s->cpu0) / 10000.0 : 0.0);
    len += describe(s->start, line + len, (int)sizeof line - len);
    if (!s->ok) { _snprintf(line + len, sizeof line - len, ": could not sample"); glog("%s", line); return; }
    len += _snprintf(line + len, sizeof line - len, ": eip ");
    len += describe((uint32_t)s->ctx.Eip, line + len, (int)sizeof line - len);
    len += _snprintf(line + len, sizeof line - len, " eax %08lx ecx %08lx edx %08lx | stack:",
                     (unsigned long)s->ctx.Eax, (unsigned long)s->ctx.Ecx, (unsigned long)s->ctx.Edx);
    for (i = 0; i < s->nstk && found < 24 && len < (int)sizeof line - 80; i++)
        if (after_call(s->stk[i])) { line[len++] = ' '; len += describe(s->stk[i], line + len, (int)sizeof line - len); found++; }
    line[len < (int)sizeof line ? len : (int)sizeof line - 1] = 0;
    glog("%s", line);
}

static DWORD WINAPI watch_main(LPVOID u)
{
    int in_stall = 0, point = 0;
    DWORD start = 0;
    (void)u;
    while (!g_stop) {
        DWORD t, since;
        Sleep(100);
        t = GetTickCount();
        since = t - (DWORD)g_watch_last_call;
        if (!in_stall) {
            if (since > STALL_MS) { in_stall = 1; point = 0; start = (DWORD)g_watch_last_call; list_threads(); }
            continue;
        }
        if (since < STALL_MS) { glog("STALL END after %lu ms", (unsigned long)(t - start)); in_stall = 0; continue; }
        if (point < N_POINTS && t - start >= k_points[point]) {
            int i;
            for (i = 0; i < g_n; i++) sample(&g_s[i]);
            glog("STALL %lu ms with no Glide calls: %d threads", (unsigned long)(t - start), g_n);
            for (i = 0; i < g_n; i++) log_sample((double)(t - start), &g_s[i]);
            point++;
        }
    }
    return 0;
}

void watch_start(void)
{
    DWORD_PTR pm = 0, sm = 0;
    if (InterlockedExchange(&g_started, 1)) return;
    p_ntqit = (NtQIT_fn)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationThread");
    GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm);
    glog("watchdog started; process CPU affinity 0x%lx of system 0x%lx, priority class 0x%lx",
         (unsigned long)pm, (unsigned long)sm, (unsigned long)GetPriorityClass(GetCurrentProcess()));
    g_wthread = CreateThread(NULL, 0, watch_main, NULL, 0, &g_wtid);
    if (g_wthread) SetThreadPriority(g_wthread, THREAD_PRIORITY_TIME_CRITICAL);
}

void watch_stop(void)
{
    if (!g_wthread) return;
    g_stop = 1;
    WaitForSingleObject(g_wthread, 1000);
    CloseHandle(g_wthread);
    g_wthread = NULL;
}
#endif
