// ultnfs2se pass-through glide2x.dll
// Shared declarations. No C runtime is used, and the DLL only imports Windows functions present
// on Windows 95 and 98 (checked by the build: build/win98_imports.txt).
#ifndef ULT_COMMON_H
#define ULT_COMMON_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

typedef unsigned int u32;
typedef unsigned char u8;

// Supported executable: NFS2SEA.EXE from the SE disc.
#define ULT_EXE_SHA1 "b71687d01966171bcdd5d653a9beaaf028fc1e2d"
#define ULT_LOG_NAME "ultnfs2se.log"
extern char g_logdir[];   // "<game folder>\\logs\\" (debug build; empty until ult_log_init), util.cpp
#define ULT_VERSION  "v7 (Release 7, display and image quality)"
#define ULT_SEEN_NAME "ultnfs2se_exe.txt"   // unsupported-exe notice already shown for this hash

// Logs (ultnfs2se.log, dashlog.txt) are written by the debug build only. The normal
// build compiles every log call to nothing.
#ifdef ULT_DEBUG
#define ULT_LOGGING 1
#endif

extern HMODULE g_self;          // this DLL
extern int     g_exe_ok;        // 1 = supported exe, 0 = unsupported, -1 = not checked

// util.cpp
extern "C" void *ult_memset(void *d, int c, u32 n);
extern "C" void *ult_memcpy(void *d, const void *s, u32 n);
#ifdef ULT_LOGGING
void  ult_log(const char *fmt, ...);
#else
static inline void ult_log(const char *, ...) {}
#endif
void  ult_log_init(void);
void  ult_compat_apply(void);   // Windows NT and later: memory and disk space fixes (compat.cpp)
void  ult_exit_process(UINT code); // the game's ExitProcess; Windows NT: TerminateProcess (compat.cpp)
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
extern "C" void ult_dash_summary(const char *ended); // debug: races, tracks and cars this session (dash.cpp)
#endif
char *ult_dir_of(char *path);   // cuts the file name off a path, returns path

// sha1.cpp
void  ult_sha1_file(const char *path, char hex[41], u32 *size);

// exe_check.cpp
void  ult_check_exe(void);

// glide_pass.cpp
void  ult_glide_report(void);

// cockpit.cpp
int   ult_cockpit_apply(void);

// night.cpp: night driving (hold N while a race loads)
void  ult_night_race_setup(void);
extern "C" void ult_night_race_end(void);
#ifdef ULT_DEBUG
void  ult_night_tri(u32 a, u32 b, u32 c);   // debug: distances drawn at night
void  ult_night_frame(void);
#endif

// sysinfo.cpp (debug build): session header with the machine's specs; the 3dfx card from Glide
void  ult_sysinfo_session(void);
void  ult_sysinfo_devices(void);
void  ult_sysinfo_glide(const void *hwconfig, u32 ok, const char *version);

// crash.cpp (active in the debug build, ULT_DEBUG)
extern "C" void ult_ring_add(const char *s);
extern volatile const char *g_where;   // our routine running now, for crash reports
#ifdef ULT_DEBUG
#define ULT_WHERE(name) (g_where = (name))
#else
#define ULT_WHERE(name) ((void)0)
#endif
extern int g_glide_shut;
void  ult_crash_install(void);
void  ult_crash_hook_imports(void);

#endif
