// Debug build: the machine's specs at the start of each game session, and the 3dfx card as Glide
// reports it, so test reports need no hand-written system details. Nothing here in the normal build.
#include "../common.h"

#ifdef ULT_DEBUG

static void cpuid(u32 leaf, u32 r[4])
{
    __asm__ volatile ("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(0));
}

static int has_cpuid(void)                  // EFLAGS bit 21 can be toggled (every Pentium can)
{
    u32 a, b;
    __asm__ volatile ("pushfl\n\tpopl %0\n\tmovl %0, %1\n\txorl $0x200000, %0\n\tpushl %0\n\tpopfl\n\t"
                      "pushfl\n\tpopl %0\n\tpushl %1\n\tpopfl" : "=&r"(a), "=&r"(b));
    return ((a ^ b) & 0x200000) != 0;
}

static unsigned long long rdtsc(void)
{
    u32 lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((unsigned long long)hi << 32) | lo;
}

static void log_cpu(void)
{
    if (!has_cpuid()) { ult_log("cpu: no CPUID (before Pentium)"); return; }
    u32 r[4], max;
    char vendor[13], brand[49];
    cpuid(0, r); max = r[0];
    ult_memcpy(vendor, &r[1], 4); ult_memcpy(vendor + 4, &r[3], 4); ult_memcpy(vendor + 8, &r[2], 4); vendor[12] = 0;
    u32 sig = 0, feat = 0;
    if (max >= 1) { cpuid(1, r); sig = r[0]; feat = r[3]; }
    brand[0] = 0;
    cpuid(0x80000000u, r);
    if (r[0] >= 0x80000004u) {
        for (u32 i = 0; i < 3; i++) { cpuid(0x80000002u + i, r); ult_memcpy(brand + 16 * i, r, 16); }
        brand[48] = 0;
    }
    // clock: time stamp counter against the tick count over about 250 ms
    unsigned long mhz = 0;
    if (feat & 0x10) {
        DWORD t0 = GetTickCount();
        while (GetTickCount() == t0) { }
        t0 = GetTickCount();
        unsigned long long c0 = rdtsc();
        while (GetTickCount() - t0 < 250) { }
        unsigned long long c1 = rdtsc();
        DWORD ms = GetTickCount() - t0;
        if (ms) mhz = (unsigned long)((c1 - c0) / (ms * 1000ull));
    }
    ult_log("cpu: %s family %lu model %lu stepping %lu%s%s%s, about %lu MHz%s%s", vendor,
            (unsigned long)((sig >> 8) & 15), (unsigned long)((sig >> 4) & 15), (unsigned long)(sig & 15),
            (feat & (1u << 23)) ? ", MMX" : "", (feat & (1u << 25)) ? ", SSE" : "", (feat & (1u << 26)) ? ", SSE2" : "",
            mhz, brand[0] ? ", " : "", brand);
}

static int reg_str(HKEY root, const char *key, const char *name, char *out, DWORD size)
{
    HKEY h;
    out[0] = 0;
    if (RegOpenKeyExA(root, key, 0, KEY_READ, &h) != ERROR_SUCCESS) return 0;
    DWORD type, n = size - 1;
    int ok = RegQueryValueExA(h, name, NULL, &type, (BYTE *)out, &n) == ERROR_SUCCESS && type == REG_SZ;
    RegCloseKey(h);
    if (!ok) { out[0] = 0; return 0; }
    out[n < size ? n : size - 1] = 0;
    return 1;
}

// File version from a file's version resource (VERSION.DLL; on Windows 9x it also reads the
// 16-bit display drivers, *.drv). Logs "label: path, version a.b.c.d, N bytes" or why not.
static void log_file_version(const char *label, const char *path)
{
    static u8 buf[8192];
    DWORD dummy, n = GetFileVersionInfoSizeA((LPSTR)path, &dummy);
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD size = f != INVALID_HANDLE_VALUE ? GetFileSize(f, NULL) : 0;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (f == INVALID_HANDLE_VALUE) { ult_log("%s: %s not found", label, path); return; }
    VS_FIXEDFILEINFO *fi = 0;
    UINT len = 0;
    if (n && n <= sizeof buf && GetFileVersionInfoA((LPSTR)path, 0, n, buf) &&
        VerQueryValueA(buf, (LPSTR)"\\", (void **)&fi, &len) && fi && len >= sizeof *fi)
        ult_log("%s: %s, version %lu.%lu.%lu.%lu, %lu bytes", label, path,
                (unsigned long)HIWORD(fi->dwFileVersionMS), (unsigned long)LOWORD(fi->dwFileVersionMS),
                (unsigned long)HIWORD(fi->dwFileVersionLS), (unsigned long)LOWORD(fi->dwFileVersionLS), (unsigned long)size);
    else
        ult_log("%s: %s, no version resource, %lu bytes", label, path, (unsigned long)size);
}

static void log_display(void)
{
    // Windows 9x keeps display adapters under Services\Class\Display\0000, 0001 ...; the driver
    // files are named in each adapter's DEFAULT subkey (drv: the display driver, Minivdd: its VxD)
    char key[96], val[160], sys[MAX_PATH], path[MAX_PATH];
    int found = 0;
    GetSystemDirectoryA(sys, MAX_PATH - 40);
    for (int i = 0; i < 4; i++) {
        wsprintfA(key, "System\\CurrentControlSet\\Services\\Class\\Display\\%04d", i);
        if (!reg_str(HKEY_LOCAL_MACHINE, key, "DriverDesc", val, sizeof val)) continue;
        found++;
        ult_log("display adapter %d: %s", i, val);
        char prov[80], date[40];
        reg_str(HKEY_LOCAL_MACHINE, key, "ProviderName", prov, sizeof prov);
        reg_str(HKEY_LOCAL_MACHINE, key, "DriverDate", date, sizeof date);
        if (prov[0] || date[0]) ult_log("  driver from %s, dated %s", prov[0] ? prov : "?", date[0] ? date : "?");
        lstrcatA(key, "\\DEFAULT");
        static const char *const files[2][2] = { { "drv", "  display driver" }, { "Minivdd", "  mini VDD" } };
        for (int k = 0; k < 2; k++) {
            if (!reg_str(HKEY_LOCAL_MACHINE, key, files[k][0], val, sizeof val) || !val[0]) continue;
            if (lstrlenA(sys) + lstrlenA(val) + 2 >= MAX_PATH) continue;
            lstrcpyA(path, sys); lstrcatA(path, "\\"); lstrcatA(path, val);
            log_file_version(files[k][1], path);
        }
    }
    if (!found && !(GetVersion() & 0x80000000u)) {
        // Windows NT and later: the adapters Windows reports, with the current mode of each desktop
        DISPLAY_DEVICEA dd;
        for (DWORD i = 0; i < 8; i++) {
            ult_memset(&dd, 0, sizeof dd);
            dd.cb = sizeof dd;
            if (!EnumDisplayDevicesA(NULL, i, &dd, 0)) break;
            if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
            DEVMODEA dm;
            ult_memset(&dm, 0, sizeof dm);
            dm.dmSize = sizeof dm;
            found++;
            if (EnumDisplaySettingsA(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm))
                ult_log("display adapter: %s%s, %lux%lu at %lu Hz", dd.DeviceString,
                        (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) ? " (primary)" : "",
                        (unsigned long)dm.dmPelsWidth, (unsigned long)dm.dmPelsHeight, (unsigned long)dm.dmDisplayFrequency);
            else
                ult_log("display adapter: %s%s", dd.DeviceString, (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) ? " (primary)" : "");
        }
    }
    if (!found) ult_log("display adapter: not found");
    // the 3dfx Glide driver this DLL passes through to, and fxmemmap.vxd (Voodoo Graphics and Rush)
    lstrcpyA(path, sys); lstrcatA(path, "\\glide2x.dll");
    log_file_version("3dfx Glide driver", path);
    lstrcpyA(path, sys); lstrcatA(path, "\\fxmemmap.vxd");
    if (GetFileAttributesA(path) != (DWORD)-1) log_file_version("fxmemmap", path);
    if (reg_str(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\DirectX", "Version", val, sizeof val))
        ult_log("DirectX: %s", val);
}

// ---- sound ----
// Windows 9x keeps sound (and other multimedia) drivers under Services\Class\MEDIA\0000, 0001 ...;
// "Driver" names the main driver file. Then the wave output and DirectSound devices as Windows
// lists them (WINMM is already loaded by the game; DSOUND is loaded only to list its devices),
// and the game's own sound driver EACSND.DLL.
typedef struct { WORD wMid, wPid; UINT vDriverVersion; char szPname[32]; DWORD dwFormats; WORD wChannels, wReserved1; DWORD dwSupport; } ult_waveoutcaps;
typedef UINT (__stdcall *waveOutGetNumDevs_t)(void);
typedef UINT (__stdcall *waveOutGetDevCapsA_t)(UINT, ult_waveoutcaps *, UINT);
typedef BOOL (__stdcall *dsenum_cb_t)(void *guid, const char *desc, const char *module, void *ctx);
typedef long (__stdcall *DirectSoundEnumerateA_t)(dsenum_cb_t, void *);

static BOOL __stdcall ds_device(void *guid, const char *desc, const char *module, void *ctx)
{
    int *n = (int *)ctx;
    ult_log("  DirectSound device %d: %s%s%s%s", (*n)++, desc ? desc : "?", guid ? "" : " (primary)",
            module && module[0] ? ", driver " : "", module ? module : "");
    return TRUE;
}

static void log_sound(void)
{
    char key[96], val[160], sys[MAX_PATH], path[MAX_PATH];
    int found = 0;
    GetSystemDirectoryA(sys, MAX_PATH - 40);
    for (int i = 0; i < 16; i++) {
        wsprintfA(key, "System\\CurrentControlSet\\Services\\Class\\MEDIA\\%04d", i);
        if (!reg_str(HKEY_LOCAL_MACHINE, key, "DriverDesc", val, sizeof val)) continue;
        found++;
        ult_log("media device %d: %s", i, val);
        char prov[80], date[40];
        reg_str(HKEY_LOCAL_MACHINE, key, "ProviderName", prov, sizeof prov);
        reg_str(HKEY_LOCAL_MACHINE, key, "DriverDate", date, sizeof date);
        if (prov[0] || date[0]) ult_log("  driver from %s, dated %s", prov[0] ? prov : "?", date[0] ? date : "?");
        if (reg_str(HKEY_LOCAL_MACHINE, key, "Driver", val, sizeof val) && val[0] &&
            lstrlenA(sys) + lstrlenA(val) + 2 < MAX_PATH) {
            lstrcpyA(path, sys); lstrcatA(path, "\\"); lstrcatA(path, val);
            log_file_version("  driver file", path);
        }
    }
    if (!found) ult_log("media devices: none found in the registry");

    HMODULE wm = LoadLibraryA("winmm.dll");
    waveOutGetNumDevs_t num = wm ? (waveOutGetNumDevs_t)GetProcAddress(wm, "waveOutGetNumDevs") : 0;
    waveOutGetDevCapsA_t caps = wm ? (waveOutGetDevCapsA_t)GetProcAddress(wm, "waveOutGetDevCapsA") : 0;
    if (num && caps) {
        UINT n = num();
        ult_log("wave output devices: %u", n);
        for (UINT d = 0; d < n && d < 8; d++) {
            ult_waveoutcaps c;
            ult_memset(&c, 0, sizeof c);
            if (caps(d, &c, sizeof c)) continue;
            c.szPname[31] = 0;
            ult_log("  wave out %u: %s, driver version %u.%u, %u channel%s, maker %u product %u", d, c.szPname,
                    (c.vDriverVersion >> 8) & 0xff, c.vDriverVersion & 0xff, c.wChannels, c.wChannels == 1 ? "" : "s",
                    c.wMid, c.wPid);
        }
    }
    if (wm) FreeLibrary(wm);

    HMODULE ds = LoadLibraryA("dsound.dll");
    DirectSoundEnumerateA_t en = ds ? (DirectSoundEnumerateA_t)GetProcAddress(ds, "DirectSoundEnumerateA") : 0;
    if (en) {
        int n = 0;
        ult_log("DirectSound devices:");
        en(ds_device, &n);
        if (!n) ult_log("  none");
    } else ult_log("DirectSound: dsound.dll not available");
    if (ds) FreeLibrary(ds);

    // the game's own sound driver, in the game folder (the exe's folder)
    GetModuleFileNameA(NULL, path, MAX_PATH - 16);
    ult_dir_of(path);
    lstrcatA(path, "eacsnd.dll");
    char hex[41];
    u32 size = 0;
    if (GetFileAttributesA(path) != (DWORD)-1) {
        ult_sha1_file(path, hex, &size);
        ult_log("game sound driver: %s, %lu bytes, SHA-1 %s", path, (unsigned long)size, hex);
    } else ult_log("game sound driver: %s not found", path);
}

// Session header: once per game launch (the game loads this DLL more than once; a process
// environment variable marks the session as started).
void ult_sysinfo_session(void)
{
    char v[4];
    if (GetEnvironmentVariableA("ULTNFS2SE_SESSION", v, sizeof v)) return;
    SetEnvironmentVariableA("ULTNFS2SE_SESSION", "1");
    SYSTEMTIME t;
    GetLocalTime(&t);
    ult_log("");
    ult_log("==== session %04d-%02d-%02d %02d:%02d:%02d, process %lu ====", t.wYear, t.wMonth, t.wDay,
            t.wHour, t.wMinute, t.wSecond, (unsigned long)GetCurrentProcessId());
    char path[MAX_PATH], hex[41];
    u32 size;
    GetModuleFileNameA(g_self, path, MAX_PATH);
    ult_sha1_file(path, hex, &size);
    ult_log("this DLL: %s, %lu bytes, SHA-1 %s, %s (debug build)", path, (unsigned long)size, hex, ULT_VERSION);
    // which PC: the computer name, from the registry on every Windows
    char pc[64];
    if (reg_str(HKEY_LOCAL_MACHINE, "System\\CurrentControlSet\\Control\\ComputerName\\ComputerName", "ComputerName", pc, sizeof pc))
        ult_log("pc: %s", pc);
    OSVERSIONINFOA os;
    ult_memset(&os, 0, sizeof os);
    os.dwOSVersionInfoSize = sizeof os;
    if (GetVersionExA(&os))
        ult_log("windows: %lu.%lu build %lu%s%s", (unsigned long)os.dwMajorVersion, (unsigned long)os.dwMinorVersion,
                (unsigned long)(os.dwBuildNumber & 0xffff), os.szCSDVersion[0] ? ", " : "", os.szCSDVersion);
    if (!(GetVersion() & 0x80000000u)) {
        // Windows NT and later report 6.2 to a program without a manifest; the registry has the real one
        static const char cv[] = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
        char build[16], disp[24], prod[64];
        DWORD ubr = 0, n = sizeof ubr, ty;
        HKEY k;
        build[0] = disp[0] = prod[0] = 0;
        reg_str(HKEY_LOCAL_MACHINE, cv, "CurrentBuild", build, sizeof build);
        reg_str(HKEY_LOCAL_MACHINE, cv, "DisplayVersion", disp, sizeof disp);
        reg_str(HKEY_LOCAL_MACHINE, cv, "ProductName", prod, sizeof prod);
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, cv, 0, KEY_READ, &k) == ERROR_SUCCESS) {
            if (RegQueryValueExA(k, "UBR", NULL, &ty, (BYTE *)&ubr, &n) != ERROR_SUCCESS || ty != REG_DWORD) ubr = 0;
            RegCloseKey(k);
        }
        u32 b = 0;
        for (const char *q = build; *q >= '0' && *q <= '9'; q++) b = b * 10 + (u32)(*q - '0');
        // the registry's ProductName still says "Windows 10" on Windows 11: build 22000 and later is 11
        ult_log("windows (actual): %s, build %s.%lu%s%s (%s)", b >= 22000 ? "Windows 11" : b >= 10240 ? "Windows 10" : "Windows NT",
                build[0] ? build : "?", (unsigned long)ubr, disp[0] ? ", " : "", disp, prod[0] ? prod : "?");
    }
    log_cpu();
    MEMORYSTATUS ms;
    ms.dwLength = sizeof ms;
    GlobalMemoryStatus(&ms);
    ult_log("memory: %lu MB%s", (unsigned long)((ms.dwTotalPhys + 512 * 1024) >> 20),
            (GetVersion() & 0x80000000u) ? "" : " (as a 32-bit program sees it; the PC may have more)");
}

// Graphics and sound devices: on the game's first Glide call (outside DllMain, where loading
// other DLLs such as DSOUND is not safe), once per session.
void ult_sysinfo_devices(void)
{
    static int done;
    if (done) return;
    done = 1;
    log_display();
    log_sound();
}

// After the game's grSstQueryHardware: the Glide 2 hardware configuration it was given.
// Layout (Glide 2.x sst1vid.h / glide.h): num_sst, then per board a type and a union whose
// Voodoo, Voodoo 2 and SST-96 forms start fbRam, then (Voodoo, Voodoo 2) fbiRev, nTexelfx,
// sliDetect, tmuConfig[3] {tmuRev, tmuRam}, or (SST-96) nTexelfx, tmuConfig {tmuRev, tmuRam}.
void ult_sysinfo_glide(const void *hw, u32 ok, const char *version)
{
    static int done;
    if (done) return;
    done = 1;
    ult_log("glide: version %s", version && version[0] ? version : "(not reported)");
    if (!ok || !hw) { ult_log("glide: no 3dfx hardware reported"); return; }
    const int *p = (const int *)hw;
    int n = p[0];
    if (n < 0 || n > 4) n = 0;
    ult_log("glide: %d 3dfx board%s", n, n == 1 ? "" : "s");
    static const char *const types[] = { "Voodoo Graphics (or later, as Glide 2 reports it)", "SST-96 (Voodoo Rush)", "AT3D", "Voodoo 2" };
    for (int i = 0; i < n; i++) {
        const int *s = p + 1 + i * 11;              // type + 40-byte union
        int type = s[0];
        const char *tn = (type >= 0 && type < 4) ? types[type] : "unknown";
        if (type == 1) {
            ult_log("glide board %d: type %d %s, frame buffer %d MB, %d TMU, TMU 0 %d MB", i, type, tn, s[1], s[2], s[4]);
        } else {
            int ntmu = s[3];
            if (ntmu < 0 || ntmu > 3) ntmu = 0;
            char tmus[64];
            int k = 0;
            tmus[0] = 0;
            for (int t = 0; t < ntmu; t++)
                k += wsprintfA(tmus + k, "%sTMU %d %d MB", t ? ", " : "", t, s[6 + 2 * t]);
            ult_log("glide board %d: type %d %s, frame buffer %d MB, FBI rev %d, %d TMU (%s), SLI %s", i, type, tn,
                    s[1], s[2], ntmu, tmus, s[4] ? "yes" : "no");
        }
    }
}

#endif   // the normal build has none of this and never calls it
