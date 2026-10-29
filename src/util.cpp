// Small helpers and the log file (in the DLL's folder, i.e. the game folder).
#include "common.h"
#include <stdarg.h>

#ifdef ULT_LOGGING
static char g_logpath[MAX_PATH];
#endif

// The compilers may emit calls to memset/memcpy for struct copies; provide them.
extern "C" void *ult_memset(void *d, int c, u32 n)
{
    u8 *p = (u8 *)d;
    while (n--) *p++ = (u8)c;
    return d;
}

extern "C" void *ult_memcpy(void *d, const void *s, u32 n)
{
    u8 *p = (u8 *)d; const u8 *q = (const u8 *)s;
    while (n--) *p++ = *q++;
    return d;
}

#if defined(__GNUC__)
extern "C" void *memset(void *d, int c, size_t n) { return ult_memset(d, c, (u32)n); }
extern "C" void *memcpy(void *d, const void *s, size_t n) { return ult_memcpy(d, s, (u32)n); }
#endif

char *ult_dir_of(char *path)
{
    int i = lstrlenA(path);
    while (i > 0 && path[i - 1] != '\\' && path[i - 1] != '/' && path[i - 1] != ':') i--;
    path[i] = 0;
    return path;
}

#ifdef ULT_LOGGING
void ult_log_init(void)
{
    if (!GetModuleFileNameA(g_self, g_logpath, MAX_PATH - 32)) { g_logpath[0] = 0; return; }
    ult_dir_of(g_logpath);
    lstrcatA(g_logpath, ULT_LOG_NAME);
    ult_sysinfo_session();       // once per game launch: date, time and the machine's specs
}

// Appends one line: "[hh:mm:ss.mmm] text\r\n" (local time; the date is in each session header). Opens and closes the file each time so nothing is lost
// if the game crashes.
void ult_log(const char *fmt, ...)
{
    char line[1100], text[1024];
    va_list ap;
    if (!g_logpath[0]) return;
    va_start(ap, fmt);
    wvsprintfA(text, fmt, ap);
    va_end(ap);
    ult_ring_add(text);
    SYSTEMTIME t;
    GetLocalTime(&t);
    int n = wsprintfA(line, "[%02d:%02d:%02d.%03d] %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
    HANDLE h = CreateFileA(g_logpath, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, NULL, FILE_END);
    DWORD w;
    WriteFile(h, line, (DWORD)n, &w, NULL);
    CloseHandle(h);
}
#else
void ult_log_init(void) {}
#endif
