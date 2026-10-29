// Checks the running exe against the supported NFS2SEA.EXE hash. The cockpit is applied only
// when this passes; with any other exe the game runs on plain pass-through.
//
// The game loads glide2x.dll twice at start-up (a detection load that it frees, then the real
// one), and this DLL's data is reset in between. The result is kept in a process environment
// variable so the exe is hashed once per launch (about 0.5 s on a Pentium-class PC).
//
// Unsupported exe: a notice on the first load, before the game takes the screen (the spike
// showed one on the first Glide call ends up hidden behind the full-screen display). Shown once
// per exe: the hash is recorded in ULT_SEEN_NAME in the game folder.
#include "common.h"

int g_exe_ok = -1;

static void seen_path(char *out)
{
    GetModuleFileNameA(g_self, out, MAX_PATH - 32);
    ult_dir_of(out);
    lstrcatA(out, ULT_SEEN_NAME);
}

static int already_seen(const char *hex)
{
    char path[MAX_PATH], buf[64];
    DWORD r = 0;
    seen_path(path);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    ReadFile(h, buf, 40, &r, NULL);
    CloseHandle(h);
    buf[r] = 0;
    return r == 40 && lstrcmpiA(buf, hex) == 0;
}

static void mark_seen(const char *hex)
{
    char path[MAX_PATH];
    DWORD w;
    seen_path(path);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    WriteFile(h, hex, 40, &w, NULL);
    CloseHandle(h);
}

void ult_check_exe(void)
{
    char path[MAX_PATH], hex[41], env[8];
    u32 size;
    if (g_exe_ok != -1) return;
    if (GetEnvironmentVariableA("ULTNFS2SE_EXE", env, sizeof env) == 1) {   // already checked this launch
        g_exe_ok = env[0] == '1';
        return;
    }
    GetModuleFileNameA(NULL, path, MAX_PATH);
    ult_sha1_file(path, hex, &size);
    g_exe_ok = lstrcmpiA(hex, ULT_EXE_SHA1) == 0;
    SetEnvironmentVariableA("ULTNFS2SE_EXE", g_exe_ok ? "1" : "0");
    ult_log("exe %s, %lu bytes, SHA-1 %s: %s", path, (unsigned long)size, hex,
            g_exe_ok ? "supported" : "NOT the supported NFS2SEA.EXE");
    if (!g_exe_ok) {
        if (already_seen(hex)) { ult_log("unsupported-exe notice already shown for this exe"); return; }
        MessageBoxA(NULL,
                    "This version of the game's exe is not the one this patch supports.\n"
                    "The cockpit will be disabled; the game will run as normal.\n\n"
                    "This message is shown once.",
                    "ultnfs2se", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
        mark_seen(hex);
        ult_log("unsupported-exe notice shown");
    }
}
