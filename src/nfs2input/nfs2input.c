/*
 * nfs2input.dll (ultnfs2se) - game controllers through SDL3, for Windows NT and later.
 *
 * The game reads controllers through DirectInput 5: it lists the joysticks once at start-up,
 * opens each with the standard joystick data format (DIJOYSTATE) and reads it with Poll and
 * GetDeviceState. Our glide2x.dll points the exe's DirectInputCreateA import here on Windows NT
 * and later only (compat.cpp); Windows 9x keeps DirectInput as it is.
 *
 * What the game gets:
 *  - the real DirectInput (System folder dinput.dll) for the keyboard, the mouse and any
 *    controller SDL does not handle as a gamepad, such as wheels and pedals (force feedback
 *    included);
 *  - two virtual joysticks, "Gamepad 1" and "Gamepad 2" (split screen), always present, each
 *    filled from SDL's first and second gamepad when the game reads it. With no gamepad
 *    connected they read centred and released, so unplugging never fails a read and a gamepad
 *    connected later just starts working. Gamepads SDL takes over are left out of the real
 *    DirectInput list, so they do not appear twice.
 *
 * Layout (SDL's positions, the same on every gamepad; mappings from SDL and, if present, the
 * community database gamecontrollerdb.txt next to this DLL):
 *   X, Y      left stick              Z, Rz    left trigger, right trigger (separate)
 *   slider 0  right stick X           slider 1 right stick Y
 *   hat 0     D-pad (also moves X and Y to full while the left stick is near centre, as the
 *             game's menus read only the stick)
 * Start also works as the game's pause key (Escape), sent to the game window.
 *   buttons   1 bottom face, 2 right face, 3 left face, 4 top face, 5 left shoulder,
 *             6 right shoulder, 7 back, 8 start, 9 left stick, 10 right stick
 * The game reads X, Y, Z, Rz, both sliders, the first hat and the buttons (never Rx or Ry).
 *
 * Normal build: no log. Debug build: logs\nfs2input.log.
 */
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0500
#include <windows.h>
#include <dinput.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdbool.h>
#ifdef ULT_DEBUG
#define NFS2_DEBUG 1
#else
#define NFS2_DEBUG 0
#endif
#ifndef NFS2_VERSION_LINE
#define NFS2_VERSION_LINE "dev"
#endif

#define NPADS 2
#define NBUTTONS 10

/* ---- log ------------------------------------------------------------------- */
static HANDLE g_logf = INVALID_HANDLE_VALUE;
static char g_dir[MAX_PATH];
static LARGE_INTEGER g_qpf, g_qpc0;

static double now_ms(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)(c.QuadPart - g_qpc0.QuadPart) * 1000.0 / (double)g_qpf.QuadPart;
}

static void ilog(const char *fmt, ...)
{
    char buf[1024];
    int n;
    DWORD w;
    va_list ap;
    if (g_logf == INVALID_HANDLE_VALUE) return;
    n = _snprintf(buf, sizeof buf, "[%10.1f ms] ", now_ms());
    va_start(ap, fmt);
    n += _vsnprintf(buf + n, sizeof buf - n - 3, fmt, ap);
    va_end(ap);
    if (n < 0 || n > (int)sizeof buf - 3) n = (int)sizeof buf - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';
    WriteFile(g_logf, buf, (DWORD)n, &w, NULL);
}

/* ---- SDL3, loaded at run time ------------------------------------------------ */
typedef uint32_t SDL_JoystickID;
typedef struct SDL_Gamepad SDL_Gamepad;
#define SDL_INIT_GAMEPAD 0x00002000u
enum { AX_LEFTX, AX_LEFTY, AX_RIGHTX, AX_RIGHTY, AX_LT, AX_RT };
enum { B_SOUTH, B_EAST, B_WEST, B_NORTH, B_BACK, B_GUIDE, B_START, B_LSTICK, B_RSTICK, B_LSHOULDER,
       B_RSHOULDER, B_DUP, B_DDOWN, B_DLEFT, B_DRIGHT };

static struct {
    HMODULE dll;
    bool (__cdecl *InitSubSystem)(uint32_t);
    bool (__cdecl *SetHint)(const char *, const char *);
    const char *(__cdecl *GetError)(void);
    SDL_JoystickID *(__cdecl *GetGamepads)(int *);
    SDL_Gamepad *(__cdecl *OpenGamepad)(SDL_JoystickID);
    void (__cdecl *CloseGamepad)(SDL_Gamepad *);
    bool (__cdecl *GamepadConnected)(SDL_Gamepad *);
    SDL_JoystickID (__cdecl *GetGamepadID)(SDL_Gamepad *);
    int16_t (__cdecl *GetGamepadAxis)(SDL_Gamepad *, int);
    bool (__cdecl *GetGamepadButton)(SDL_Gamepad *, int);
    void (__cdecl *UpdateGamepads)(void);
    uint16_t (__cdecl *GetGamepadVendor)(SDL_Gamepad *);
    uint16_t (__cdecl *GetGamepadProduct)(SDL_Gamepad *);
    const char *(__cdecl *GetGamepadName)(SDL_Gamepad *);
    int (__cdecl *AddGamepadMappingsFromFile)(const char *);
    void (__cdecl *free)(void *);
#ifdef ULT_DEBUG
    SDL_JoystickID (__cdecl *AttachVirtualJoystick)(const void *);
    void *(__cdecl *OpenJoystick)(SDL_JoystickID);
    bool (__cdecl *SetJoystickVirtualAxis)(void *, int, int16_t);
    bool (__cdecl *SetJoystickVirtualButton)(void *, int, bool);
#endif
} sdl;

static CRITICAL_SECTION g_cs;
static int g_sdl_state;                 /* 0 not tried, 1 ready, -1 failed */
static SDL_Gamepad *g_pad[NPADS];
static double g_last_update, g_last_scan;

static int load_sdl(void)
{
    char path[MAX_PATH];
    _snprintf(path, sizeof path, "%sSDL3.dll", g_dir);
    sdl.dll = LoadLibraryA(path);
    if (!sdl.dll) sdl.dll = LoadLibraryA("SDL3.dll");
    if (!sdl.dll) { ilog("SDL3.dll not found: no gamepads (keyboard, mouse and DirectInput devices still work)"); return 0; }
#define GET(f, n) *(FARPROC *)&sdl.f = GetProcAddress(sdl.dll, "SDL_" n); if (!sdl.f) { ilog("SDL3.dll has no SDL_" n); return 0; }
    GET(InitSubSystem, "InitSubSystem") GET(SetHint, "SetHint") GET(GetError, "GetError")
    GET(GetGamepads, "GetGamepads") GET(OpenGamepad, "OpenGamepad") GET(CloseGamepad, "CloseGamepad")
    GET(GamepadConnected, "GamepadConnected") GET(GetGamepadID, "GetGamepadID")
    GET(GetGamepadAxis, "GetGamepadAxis") GET(GetGamepadButton, "GetGamepadButton")
    GET(UpdateGamepads, "UpdateGamepads") GET(GetGamepadVendor, "GetGamepadVendor")
    GET(GetGamepadProduct, "GetGamepadProduct") GET(GetGamepadName, "GetGamepadName")
    GET(AddGamepadMappingsFromFile, "AddGamepadMappingsFromFile") GET(free, "free")
#ifdef ULT_DEBUG
    GET(AttachVirtualJoystick, "AttachVirtualJoystick") GET(OpenJoystick, "OpenJoystick")
    GET(SetJoystickVirtualAxis, "SetJoystickVirtualAxis") GET(SetJoystickVirtualButton, "SetJoystickVirtualButton")
#endif
#undef GET
    return 1;
}

/* Gamepads keep their slot while connected; new ones take the lowest free slot. Called with g_cs held. */
static void scan_pads(void)
{
    int n = 0, i, k;
    SDL_JoystickID *ids;
    for (i = 0; i < NPADS; i++)
        if (g_pad[i] && !sdl.GamepadConnected(g_pad[i])) {
            ilog("gamepad %d disconnected", i + 1);
            sdl.CloseGamepad(g_pad[i]);
            g_pad[i] = NULL;
        }
    ids = sdl.GetGamepads(&n);
    if (!ids) return;
    for (k = 0; k < n; k++) {
        int used = 0;
        for (i = 0; i < NPADS; i++) if (g_pad[i] && sdl.GetGamepadID(g_pad[i]) == ids[k]) used = 1;
        if (used) continue;
        for (i = 0; i < NPADS && g_pad[i]; i++) {}
        if (i == NPADS) break;
        g_pad[i] = sdl.OpenGamepad(ids[k]);
        if (g_pad[i])
            ilog("gamepad %d: %s (vendor %04x, product %04x)", i + 1, sdl.GetGamepadName(g_pad[i]) ? sdl.GetGamepadName(g_pad[i]) : "?",
                 sdl.GetGamepadVendor(g_pad[i]), sdl.GetGamepadProduct(g_pad[i]));
    }
    sdl.free(ids);
}

#ifdef ULT_DEBUG
/* Debug build, testing without a controller (Wine): with the environment variable NFS2_VPAD=1 an
   SDL virtual gamepad is plugged in, driven by the game-folder file vpad.txt, read again whenever
   it changes. One command per line: "axis N value" (SDL gamepad axis 0..5, raw -32768..32767;
   triggers rest at -32768) or "button N 0|1" (SDL gamepad button 0..14). */
static void *g_vjoy;
static DWORD WINAPI vpad_thread(LPVOID unused)
{
    char path[MAX_PATH];
    FILETIME last = { 0, 0 };
    (void)unused;
    _snprintf(path, sizeof path, "%svpad.txt", g_dir);
    for (;;) {
        WIN32_FILE_ATTRIBUTE_DATA a;
        Sleep(50);
        if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a) || !CompareFileTime(&a.ftLastWriteTime, &last)) continue;
        last = a.ftLastWriteTime;
        {
            FILE *f = fopen(path, "r");
            char line[128];
            if (!f) continue;
            while (fgets(line, sizeof line, f)) {
                int n, v;
                if (sscanf(line, "axis %d %d", &n, &v) == 2) sdl.SetJoystickVirtualAxis(g_vjoy, n, (int16_t)v);
                else if (sscanf(line, "button %d %d", &n, &v) == 2) sdl.SetJoystickVirtualButton(g_vjoy, n, v != 0);
                else continue;
                ilog("test pad: %s", line);
            }
            fclose(f);
        }
    }
    return 0;
}

static void vpad_start(void)
{
    struct {                            /* SDL_VirtualJoystickDesc (SDL 3.2, 84 bytes on 32-bit) */
        uint32_t version; uint16_t type, padding, vendor_id, product_id, naxes, nbuttons, nballs, nhats,
                 ntouchpads, nsensors, padding2[2];
        uint32_t button_mask, axis_mask;
        const char *name;
        void *rest[11];
    } d;
    SDL_JoystickID id;
    char v[8];
    int i;
    if (!GetEnvironmentVariableA("NFS2_VPAD", v, sizeof v) || v[0] != '1') return;
    memset(&d, 0, sizeof d);
    d.version = sizeof d;
    d.type = 1;                         /* SDL_JOYSTICK_TYPE_GAMEPAD */
    d.vendor_id = 0x045e;
    d.product_id = 0x0b12;
    d.naxes = 6;
    d.nbuttons = 15;
    d.name = "Test pad (NFS2_VPAD)";
    id = sdl.AttachVirtualJoystick(&d);
    g_vjoy = id ? sdl.OpenJoystick(id) : NULL;
    if (!g_vjoy) { ilog("test pad: not attached (%s)", sdl.GetError()); return; }
    sdl.SetJoystickVirtualAxis(g_vjoy, AX_LT, -32768);
    sdl.SetJoystickVirtualAxis(g_vjoy, AX_RT, -32768);
    for (i = 0; i < 4; i++) sdl.SetJoystickVirtualAxis(g_vjoy, i, 0);
    CreateThread(NULL, 0, vpad_thread, NULL, 0, NULL);
    ilog("test pad attached (NFS2_VPAD=1); commands from vpad.txt");
}
#endif

/* Called with g_cs held. */
static int sdl_ready(void)
{
    if (g_sdl_state) return g_sdl_state > 0;
    g_sdl_state = -1;
    if (!load_sdl()) return 0;
    /* read gamepads whether or not the game window has the focus (the game decides that itself),
       and keep SDL's device messages on SDL's own thread, away from the game's threads */
    sdl.SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
    sdl.SetHint("SDL_JOYSTICK_THREAD", "1");
    if (!sdl.InitSubSystem(SDL_INIT_GAMEPAD)) { ilog("SDL gamepad start failed: %s", sdl.GetError()); return 0; }
    {
        char path[MAX_PATH];
        int n;
        _snprintf(path, sizeof path, "%sgamecontrollerdb.txt", g_dir);
        n = sdl.AddGamepadMappingsFromFile(path);
        if (n >= 0) ilog("gamecontrollerdb.txt: %d mappings added", n);
        else ilog("gamecontrollerdb.txt not loaded (SDL's own mappings only)");
    }
    g_sdl_state = 1;
#ifdef ULT_DEBUG
    vpad_start();
#endif
    scan_pads();
    g_last_scan = g_last_update = now_ms();
    ilog("SDL gamepads ready");
    return 1;
}

static void sdl_update(void)
{
    double t = now_ms();
    if (t - g_last_update < 2.0) return;      /* the game may read both pads and poll twice a frame */
    g_last_update = t;
    sdl.UpdateGamepads();
    if (t - g_last_scan >= 500.0) { g_last_scan = t; scan_pads(); }
}

/* ---- the real DirectInput ---------------------------------------------------- */
typedef HRESULT (WINAPI *DirectInputCreateA_fn)(HINSTANCE, DWORD, LPDIRECTINPUTA *, LPUNKNOWN);
static DirectInputCreateA_fn g_real_create;

/* Instance GUIDs of our two gamepads (made up for this DLL; product GUID the same with 0x50 last) */
static const GUID g_pad_guid[NPADS] = {
    { 0x6e667332, 0x696e, 0x7075, { 0x74, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 } },
    { 0x6e667332, 0x696e, 0x7075, { 0x74, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02 } },
};
static const GUID g_pad_product = { 0x6e667332, 0x696e, 0x7075, { 0x74, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50 } };
static const GUID g_iid_unknown  = { 0x00000000, 0x0000, 0x0000, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID g_iid_device   = { 0x5944e680, 0xc92e, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_iid_device2  = { 0x5944e682, 0xc92e, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_guid_x  = { 0xa36d02e0, 0xc9f3, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_guid_y  = { 0xa36d02e1, 0xc9f3, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_guid_z  = { 0xa36d02e2, 0xc9f3, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_guid_rz = { 0xa36d02e5, 0xc9f3, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_guid_sl = { 0xa36d02e4, 0xc9f3, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_guid_btn = { 0xa36d02f0, 0xc9f3, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
static const GUID g_guid_pov = { 0xa36d02f2, 0xc9f3, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };

static int guid_eq(const GUID *a, const GUID *b) { return memcmp(a, b, sizeof *a) == 0; }

/* ---- virtual gamepad: IDirectInputDevice2A ------------------------------------ */
/* our axes, in DIJOYSTATE order of use: X, Y, Z, Rz, slider 0, slider 1 */
enum { VA_X, VA_Y, VA_Z, VA_RZ, VA_S0, VA_S1, NVAXES };
static const DWORD g_vax_ofs[NVAXES] = { 0x00, 0x04, 0x08, 0x14, 0x18, 0x1c };
static const GUID *const g_vax_guid[NVAXES] = { &g_guid_x, &g_guid_y, &g_guid_z, &g_guid_rz, &g_guid_sl, &g_guid_sl };
static const char *const g_vax_name[NVAXES] = { "X Axis", "Y Axis", "Left Trigger", "Right Trigger", "Right Stick X", "Right Stick Y" };
static const char *const g_vbtn_name[NBUTTONS] = { "Button 1", "Button 2", "Button 3", "Button 4", "Left Shoulder",
                                                   "Right Shoulder", "Back", "Start", "Left Stick", "Right Stick" };
static const int g_vbtn_sdl[NBUTTONS] = { B_SOUTH, B_EAST, B_WEST, B_NORTH, B_LSHOULDER, B_RSHOULDER, B_BACK, B_START,
                                          B_LSTICK, B_RSTICK };

typedef struct VPad {
    const struct VPadVtbl *lpVtbl;
    LONG refs;
    int slot;
    LONG lo[NVAXES], hi[NVAXES];        /* DIPROP_RANGE per axis (default 0..65535, as DirectInput) */
    DWORD deadzone[NVAXES];             /* DIPROP_DEADZONE, 0..10000 */
    DWORD data_size;                    /* from SetDataFormat */
    int logged_first_read;
} VPad;

#define VP(p) ((VPad *)(p))
typedef struct VPadVtbl {
    HRESULT (WINAPI *QueryInterface)(void *, REFIID, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *GetCapabilities)(void *, LPDIDEVCAPS);
    HRESULT (WINAPI *EnumObjects)(void *, LPDIENUMDEVICEOBJECTSCALLBACKA, LPVOID, DWORD);
    HRESULT (WINAPI *GetProperty)(void *, REFGUID, LPDIPROPHEADER);
    HRESULT (WINAPI *SetProperty)(void *, REFGUID, LPCDIPROPHEADER);
    HRESULT (WINAPI *Acquire)(void *);
    HRESULT (WINAPI *Unacquire)(void *);
    HRESULT (WINAPI *GetDeviceState)(void *, DWORD, LPVOID);
    HRESULT (WINAPI *GetDeviceData)(void *, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
    HRESULT (WINAPI *SetDataFormat)(void *, LPCDIDATAFORMAT);
    HRESULT (WINAPI *SetEventNotification)(void *, HANDLE);
    HRESULT (WINAPI *SetCooperativeLevel)(void *, HWND, DWORD);
    HRESULT (WINAPI *GetObjectInfo)(void *, LPDIDEVICEOBJECTINSTANCEA, DWORD, DWORD);
    HRESULT (WINAPI *GetDeviceInfo)(void *, LPDIDEVICEINSTANCEA);
    HRESULT (WINAPI *RunControlPanel)(void *, HWND, DWORD);
    HRESULT (WINAPI *Initialize)(void *, HINSTANCE, DWORD, REFGUID);
    HRESULT (WINAPI *CreateEffect)(void *, REFGUID, LPCDIEFFECT, void **, LPUNKNOWN);
    HRESULT (WINAPI *EnumEffects)(void *, void *, LPVOID, DWORD);
    HRESULT (WINAPI *GetEffectInfo)(void *, void *, REFGUID);
    HRESULT (WINAPI *GetForceFeedbackState)(void *, LPDWORD);
    HRESULT (WINAPI *SendForceFeedbackCommand)(void *, DWORD);
    HRESULT (WINAPI *EnumCreatedEffectObjects)(void *, void *, LPVOID, DWORD);
    HRESULT (WINAPI *Escape)(void *, LPDIEFFESCAPE);
    HRESULT (WINAPI *Poll)(void *);
    HRESULT (WINAPI *SendDeviceData)(void *, DWORD, LPCDIDEVICEOBJECTDATA, LPDWORD, DWORD);
} VPadVtbl;

static HRESULT WINAPI vp_qi(void *p, REFIID riid, void **out)
{
    if (guid_eq(riid, &g_iid_unknown) || guid_eq(riid, &g_iid_device) || guid_eq(riid, &g_iid_device2)) {
        InterlockedIncrement(&VP(p)->refs);
        *out = p;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI vp_addref(void *p) { return (ULONG)InterlockedIncrement(&VP(p)->refs); }
static ULONG WINAPI vp_release(void *p)
{
    LONG r = InterlockedDecrement(&VP(p)->refs);
    if (r == 0) HeapFree(GetProcessHeap(), 0, p);
    return (ULONG)r;
}

static HRESULT WINAPI vp_caps(void *p, LPDIDEVCAPS c)
{
    (void)p;
    if (!c || c->dwSize < 0x2c) return DIERR_INVALIDPARAM;
    memset((char *)c + 4, 0, c->dwSize - 4);
    c->dwFlags = DIDC_ATTACHED;
    c->dwDevType = DIDEVTYPE_JOYSTICK | (DIDEVTYPEJOYSTICK_GAMEPAD << 8) | DIDEVTYPE_HID;
    c->dwAxes = NVAXES;
    c->dwButtons = NBUTTONS;
    c->dwPOVs = 1;
    return DI_OK;
}

/* object index -> filled instance; 0..5 axes, 6..15 buttons, 16 hat */
static int vp_object(int i, LPDIDEVICEOBJECTINSTANCEA o)
{
    DWORD size = o->dwSize;
    memset((char *)o + 4, 0, size - 4);
    if (i < NVAXES) {
        o->guidType = *g_vax_guid[i];
        o->dwOfs = g_vax_ofs[i];
        o->dwType = DIDFT_ABSAXIS | DIDFT_MAKEINSTANCE(i);
        lstrcpynA(o->tszName, g_vax_name[i], sizeof o->tszName);
        return 1;
    }
    i -= NVAXES;
    if (i < NBUTTONS) {
        o->guidType = g_guid_btn;
        o->dwOfs = 0x30 + i;
        o->dwType = DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(i);
        lstrcpynA(o->tszName, g_vbtn_name[i], sizeof o->tszName);
        return 1;
    }
    i -= NBUTTONS;
    if (i == 0) {
        o->guidType = g_guid_pov;
        o->dwOfs = 0x20;
        o->dwType = DIDFT_POV | DIDFT_MAKEINSTANCE(0);
        lstrcpynA(o->tszName, "D-pad", sizeof o->tszName);
        return 1;
    }
    return 0;
}

static HRESULT WINAPI vp_enumobjects(void *p, LPDIENUMDEVICEOBJECTSCALLBACKA cb, LPVOID ref, DWORD flags)
{
    DIDEVICEOBJECTINSTANCEA o;
    int i;
    (void)p;
    for (i = 0; ; i++) {
        o.dwSize = sizeof o;
        if (!vp_object(i, &o)) break;
        if (flags != DIDFT_ALL) {
            DWORD t = o.dwType;
            if (!((flags & DIDFT_ABSAXIS) && (t & DIDFT_ABSAXIS)) && !((flags & DIDFT_PSHBUTTON) && (t & DIDFT_PSHBUTTON))
                && !((flags & DIDFT_POV) && (t & DIDFT_POV)))
                continue;
        }
        if (cb(&o, ref) == DIENUM_STOP) break;
    }
    return DI_OK;
}

/* which axis a property header addresses: -1 the whole device, NVAXES none */
static int prop_axis(LPCDIPROPHEADER h)
{
    int i;
    if (h->dwHow == DIPH_DEVICE) return -1;
    for (i = 0; i < NVAXES; i++) {
        if (h->dwHow == DIPH_BYOFFSET && h->dwObj == g_vax_ofs[i]) return i;
        if (h->dwHow == DIPH_BYID && DIDFT_GETINSTANCE(h->dwObj) == (DWORD)i && (h->dwObj & DIDFT_ABSAXIS)) return i;
    }
    return NVAXES;
}

static HRESULT WINAPI vp_getprop(void *p, REFGUID g, LPDIPROPHEADER h)
{
    int a = prop_axis(h);
    if ((DWORD_PTR)g == (DWORD_PTR)DIPROP_RANGE) {
        if (a < 0) a = 0;
        if (a >= NVAXES) return DIERR_OBJECTNOTFOUND;
        ((LPDIPROPRANGE)h)->lMin = VP(p)->lo[a];
        ((LPDIPROPRANGE)h)->lMax = VP(p)->hi[a];
        return DI_OK;
    }
    if ((DWORD_PTR)g == (DWORD_PTR)DIPROP_DEADZONE) {
        if (a < 0) a = 0;
        if (a >= NVAXES) return DIERR_OBJECTNOTFOUND;
        ((LPDIPROPDWORD)h)->dwData = VP(p)->deadzone[a];
        return DI_OK;
    }
    return DIERR_UNSUPPORTED;
}

static HRESULT WINAPI vp_setprop(void *p, REFGUID g, LPCDIPROPHEADER h)
{
    int a = prop_axis(h), i;
    if ((DWORD_PTR)g == (DWORD_PTR)DIPROP_RANGE) {
        const DIPROPRANGE *r = (const DIPROPRANGE *)h;
        if (a >= NVAXES) return DIERR_OBJECTNOTFOUND;
        for (i = 0; i < NVAXES; i++)
            if (a < 0 || a == i) { VP(p)->lo[i] = r->lMin; VP(p)->hi[i] = r->lMax; }
        ilog("gamepad %d: axis range %ld..%ld (%s)", VP(p)->slot + 1, r->lMin, r->lMax, a < 0 ? "all axes" : g_vax_name[a]);
        return DI_OK;
    }
    if ((DWORD_PTR)g == (DWORD_PTR)DIPROP_DEADZONE) {
        if (a >= NVAXES) return DIERR_OBJECTNOTFOUND;
        for (i = 0; i < NVAXES; i++)
            if (a < 0 || a == i) VP(p)->deadzone[i] = ((const DIPROPDWORD *)h)->dwData;
        return DI_OK;
    }
    return DI_OK;               /* buffer size, saturation and the rest: accepted, nothing to do */
}

static HRESULT WINAPI vp_ok(void *p) { (void)p; return DI_OK; }

/* SDL value (-32768..32767, or 0..32767 for triggers) to the game's range, after the dead zone */
static LONG scale(const VPad *v, int a, int value, int trigger)
{
    double f = trigger ? value / 32767.0 : (value + 32768) / 65535.0 * 2.0 - 1.0;   /* trigger 0..1, stick -1..1 */
    double dz = v->deadzone[a] / 10000.0, m;
    if (f > 1.0) f = 1.0;
    if (f < -1.0) f = -1.0;
    m = f < 0 ? -f : f;
    if (dz > 0 && dz < 1) m = m <= dz ? 0 : (m - dz) / (1 - dz);
    f = f < 0 ? -m : m;
    if (trigger) return v->lo[a] + (LONG)(f * (double)(v->hi[a] - v->lo[a]) + 0.5);
    return v->lo[a] + (LONG)((f + 1.0) / 2.0 * (double)(v->hi[a] - v->lo[a]) + 0.5);
}

/* Start is the game's pause key: the game reads the keyboard from its window messages, so a Start
   press is sent to the game window as an Escape press and release (only while the game is in front). */
static HWND g_game_wnd;
static BOOL CALLBACK find_wnd(HWND w, LPARAM out)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(w) && !GetWindow(w, GW_OWNER)) {
        *(HWND *)out = w;
        return FALSE;
    }
    return TRUE;
}
static void start_button(int slot, int down)
{
    static int was[NPADS];
    HWND w;
    if (down == was[slot]) return;
    was[slot] = down;
    if (!g_game_wnd || !IsWindow(g_game_wnd)) {
        g_game_wnd = NULL;
        EnumWindows(find_wnd, (LPARAM)&g_game_wnd);
    }
    w = g_game_wnd;
    if (!w || GetForegroundWindow() != w) return;
    PostMessageA(w, down ? WM_KEYDOWN : WM_KEYUP, VK_ESCAPE, down ? 0x00010001 : 0xC0010001);
    if (down) ilog("gamepad %d: Start, sent as Escape", slot + 1);
}

static void fill_state(VPad *v, DIJOYSTATE *s)
{
    SDL_Gamepad *g;
    int i;
    memset(s, 0, sizeof *s);
    for (i = 0; i < 4; i++) s->rgdwPOV[i] = (DWORD)-1;
    EnterCriticalSection(&g_cs);
    g = sdl_ready() ? (sdl_update(), g_pad[v->slot]) : NULL;
    {
        int lx = g ? sdl.GetGamepadAxis(g, AX_LEFTX) : 0, ly = g ? sdl.GetGamepadAxis(g, AX_LEFTY) : 0;
        int lt = g ? sdl.GetGamepadAxis(g, AX_LT) : 0, rt = g ? sdl.GetGamepadAxis(g, AX_RT) : 0;
        int rx = g ? sdl.GetGamepadAxis(g, AX_RIGHTX) : 0, ry = g ? sdl.GetGamepadAxis(g, AX_RIGHTY) : 0;
        s->lX = scale(v, VA_X, lx, 0);
        s->lY = scale(v, VA_Y, ly, 0);
        s->lZ = scale(v, VA_Z, lt, 1);
        s->lRz = scale(v, VA_RZ, rt, 1);
        s->rglSlider[0] = scale(v, VA_S0, rx, 0);
        s->rglSlider[1] = scale(v, VA_S1, ry, 0);
        s->lRx = s->lRy = (v->lo[VA_X] + v->hi[VA_X]) / 2;
    }
    if (g) {
        int up = sdl.GetGamepadButton(g, B_DUP), dn = sdl.GetGamepadButton(g, B_DDOWN);
        int lf = sdl.GetGamepadButton(g, B_DLEFT), rg = sdl.GetGamepadButton(g, B_DRIGHT);
        static const int pov[3][3] = { { 31500, 0, 4500 }, { 27000, -1, 9000 }, { 22500, 18000, 13500 } };
        int row = up && !dn ? 0 : dn && !up ? 2 : 1, col = lf && !rg ? 0 : rg && !lf ? 2 : 1;
        s->rgdwPOV[0] = (DWORD)pov[row][col];
        /* The game's menus move with the stick only, never the hat: the D-pad also moves the stick
           axes to full, while the stick itself is near centre. */
        if (col != 1 && s->lX > v->lo[VA_X] + (v->hi[VA_X] - v->lo[VA_X]) / 4
                     && s->lX < v->hi[VA_X] - (v->hi[VA_X] - v->lo[VA_X]) / 4)
            s->lX = col == 0 ? v->lo[VA_X] : v->hi[VA_X];
        if (row != 1 && s->lY > v->lo[VA_Y] + (v->hi[VA_Y] - v->lo[VA_Y]) / 4
                     && s->lY < v->hi[VA_Y] - (v->hi[VA_Y] - v->lo[VA_Y]) / 4)
            s->lY = row == 0 ? v->lo[VA_Y] : v->hi[VA_Y];
        for (i = 0; i < NBUTTONS; i++) s->rgbButtons[i] = sdl.GetGamepadButton(g, g_vbtn_sdl[i]) ? 0x80 : 0;
    }
    start_button(v->slot, g && sdl.GetGamepadButton(g, B_START));
    LeaveCriticalSection(&g_cs);
}

static HRESULT WINAPI vp_getstate(void *p, DWORD size, LPVOID data)
{
    DIJOYSTATE s;
    VPad *v = VP(p);
    if (!data || size == 0) return DIERR_INVALIDPARAM;
    fill_state(v, &s);
    memset(data, 0, size);
    memcpy(data, &s, size < sizeof s ? size : sizeof s);
    if (!v->logged_first_read) {
        v->logged_first_read = 1;
        ilog("gamepad %d: first read by the game (%lu bytes)", v->slot + 1, size);
    }
#ifdef ULT_DEBUG
    {
        /* debug: each change of direction (left stick or D-pad past 30%) or button, at once, to
           compare with the menu moves glide2x.dll logs ("menu stick:" in ultnfs2se.log) */
        static unsigned last_in[NPADS];
        LONG xm = (v->lo[VA_X] + v->hi[VA_X]) / 2, xr = (v->hi[VA_X] - v->lo[VA_X]) * 3 / 20;
        LONG ym = (v->lo[VA_Y] + v->hi[VA_Y]) / 2, yr = (v->hi[VA_Y] - v->lo[VA_Y]) * 3 / 20;
        unsigned in = (s.lX < xm - xr ? 1u : 0) | (s.lX > xm + xr ? 2u : 0) | (s.lY < ym - yr ? 4u : 0)
                    | (s.lY > ym + yr ? 8u : 0);
        int b;
        for (b = 0; b < NBUTTONS; b++) if (s.rgbButtons[b]) in |= 16u << b;
        if (in != last_in[v->slot]) {
            last_in[v->slot] = in;
            ilog("gamepad %d input:%s%s%s%s%s%s%s%s%s%s%s%s%s%s%s", v->slot + 1, in ? "" : " none",
                 in & 1 ? " left" : "", in & 2 ? " right" : "", in & 4 ? " up" : "", in & 8 ? " down" : "",
                 in & 16 ? " A" : "", in & 32 ? " B" : "", in & 64 ? " X" : "", in & 128 ? " Y" : "",
                 in & 256 ? " LB" : "", in & 512 ? " RB" : "", in & 1024 ? " Back" : "", in & 2048 ? " Start" : "",
                 in & 4096 ? " LS" : "", in & 8192 ? " RS" : "");
        }
    }
    {
        /* debug: the state read, at most every 2 s and only when it changed */
        static double last_t[NPADS];
        static DIJOYSTATE last[NPADS];
        static long reads[NPADS];
        double t = now_ms();
        reads[v->slot]++;
        if (t - last_t[v->slot] >= 2000.0 && memcmp(&last[v->slot], &s, sizeof s)) {
            last_t[v->slot] = t;
            last[v->slot] = s;
            ilog("gamepad %d read (%ld reads): X %ld Y %ld Z %ld Rz %ld sliders %ld %ld hat %ld buttons %02x%02x%02x%02x%02x%02x%02x%02x%02x%02x",
                 v->slot + 1, reads[v->slot], s.lX, s.lY, s.lZ, s.lRz, s.rglSlider[0], s.rglSlider[1], (long)s.rgdwPOV[0],
                 s.rgbButtons[0], s.rgbButtons[1], s.rgbButtons[2], s.rgbButtons[3], s.rgbButtons[4], s.rgbButtons[5],
                 s.rgbButtons[6], s.rgbButtons[7], s.rgbButtons[8], s.rgbButtons[9]);
        }
    }
#endif
    return DI_OK;
}

static HRESULT WINAPI vp_getdata(void *p, DWORD sz, LPDIDEVICEOBJECTDATA d, LPDWORD n, DWORD f)
{
    (void)p; (void)sz; (void)d; (void)f;
    if (n) *n = 0;
    return DI_OK;
}

static HRESULT WINAPI vp_setformat(void *p, LPCDIDATAFORMAT f)
{
    if (!f) return DIERR_INVALIDPARAM;
    VP(p)->data_size = f->dwDataSize;
    if (f->dwDataSize != sizeof(DIJOYSTATE))
        ilog("gamepad %d: data format of %lu bytes (DIJOYSTATE expected); the first %u bytes are filled",
             VP(p)->slot + 1, f->dwDataSize, (unsigned)sizeof(DIJOYSTATE));
    return DI_OK;
}
static HRESULT WINAPI vp_setevent(void *p, HANDLE h) { (void)p; (void)h; return DI_OK; }
static HRESULT WINAPI vp_setcoop(void *p, HWND w, DWORD f) { (void)p; (void)w; (void)f; return DI_OK; }

static HRESULT WINAPI vp_objinfo(void *p, LPDIDEVICEOBJECTINSTANCEA o, DWORD obj, DWORD how)
{
    int i;
    DIDEVICEOBJECTINSTANCEA t;
    (void)p;
    for (i = 0; ; i++) {
        t.dwSize = sizeof t;
        if (!vp_object(i, &t)) return DIERR_OBJECTNOTFOUND;
        if ((how == DIPH_BYOFFSET && t.dwOfs == obj) || (how == DIPH_BYID && (t.dwType & 0xffff00ff) == (obj & 0xffff00ff))) {
            DWORD size = o->dwSize;
            memcpy((char *)o + 4, (char *)&t + 4, (size < sizeof t ? size : sizeof t) - 4);
            return DI_OK;
        }
    }
}

static void pad_instance(int slot, LPDIDEVICEINSTANCEA d)
{
    DWORD size = d->dwSize;
    memset((char *)d + 4, 0, size - 4);
    d->guidInstance = g_pad_guid[slot];
    d->guidProduct = g_pad_product;
    d->dwDevType = DIDEVTYPE_JOYSTICK | (DIDEVTYPEJOYSTICK_GAMEPAD << 8) | DIDEVTYPE_HID;
    _snprintf(d->tszInstanceName, sizeof d->tszInstanceName, "Gamepad %d", slot + 1);
    _snprintf(d->tszProductName, sizeof d->tszProductName, "Gamepad %d", slot + 1);
}

static HRESULT WINAPI vp_devinfo(void *p, LPDIDEVICEINSTANCEA d)
{
    if (!d || d->dwSize < 0x22c) return DIERR_INVALIDPARAM;
    pad_instance(VP(p)->slot, d);
    return DI_OK;
}
static HRESULT WINAPI vp_cpl(void *p, HWND w, DWORD f) { (void)p; (void)w; (void)f; return DI_OK; }
static HRESULT WINAPI vp_init(void *p, HINSTANCE i, DWORD v, REFGUID g) { (void)p; (void)i; (void)v; (void)g; return DI_OK; }
/* no force feedback on the gamepads (wheels keep theirs through the real DirectInput) */
static HRESULT WINAPI vp_createeffect(void *p, REFGUID g, LPCDIEFFECT e, void **o, LPUNKNOWN u)
{ (void)p; (void)g; (void)e; (void)u; if (o) *o = NULL; return DIERR_UNSUPPORTED; }
static HRESULT WINAPI vp_enumeffects(void *p, void *cb, LPVOID r, DWORD t) { (void)p; (void)cb; (void)r; (void)t; return DI_OK; }
static HRESULT WINAPI vp_effectinfo(void *p, void *i, REFGUID g) { (void)p; (void)i; (void)g; return DIERR_UNSUPPORTED; }
static HRESULT WINAPI vp_ffstate(void *p, LPDWORD s) { (void)p; (void)s; return DIERR_UNSUPPORTED; }
static HRESULT WINAPI vp_ffcmd(void *p, DWORD c) { (void)p; (void)c; return DIERR_UNSUPPORTED; }
static HRESULT WINAPI vp_enumcreated(void *p, void *cb, LPVOID r, DWORD f) { (void)p; (void)cb; (void)r; (void)f; return DI_OK; }
static HRESULT WINAPI vp_escape(void *p, LPDIEFFESCAPE e) { (void)p; (void)e; return DIERR_UNSUPPORTED; }
static HRESULT WINAPI vp_senddata(void *p, DWORD sz, LPCDIDEVICEOBJECTDATA d, LPDWORD n, DWORD f)
{ (void)p; (void)sz; (void)d; (void)f; if (n) *n = 0; return DI_OK; }

static const VPadVtbl g_vpad_vtbl = {
    vp_qi, vp_addref, vp_release, vp_caps, vp_enumobjects, vp_getprop, vp_setprop, vp_ok, vp_ok,
    vp_getstate, vp_getdata, vp_setformat, vp_setevent, vp_setcoop, vp_objinfo, vp_devinfo, vp_cpl, vp_init,
    vp_createeffect, vp_enumeffects, vp_effectinfo, vp_ffstate, vp_ffcmd, vp_enumcreated, vp_escape,
    vp_ok /* Poll: DI_OK, which the game takes as success */, vp_senddata,
};

static VPad *vpad_new(int slot)
{
    VPad *v = (VPad *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *v);
    int i;
    if (!v) return NULL;
    v->lpVtbl = &g_vpad_vtbl;
    v->refs = 1;
    v->slot = slot;
    for (i = 0; i < NVAXES; i++) { v->lo[i] = 0; v->hi[i] = 65535; }
    return v;
}

/* ---- IDirectInputA wrapper ----------------------------------------------------- */
typedef struct DIWrap {
    const struct DIWrapVtbl *lpVtbl;
    LONG refs;
    LPDIRECTINPUTA real;
} DIWrap;
#define DW(p) ((DIWrap *)(p))
typedef struct DIWrapVtbl {
    HRESULT (WINAPI *QueryInterface)(void *, REFIID, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *CreateDevice)(void *, REFGUID, LPDIRECTINPUTDEVICEA *, LPUNKNOWN);
    HRESULT (WINAPI *EnumDevices)(void *, DWORD, LPDIENUMDEVICESCALLBACKA, LPVOID, DWORD);
    HRESULT (WINAPI *GetDeviceStatus)(void *, REFGUID);
    HRESULT (WINAPI *RunControlPanel)(void *, HWND, DWORD);
    HRESULT (WINAPI *Initialize)(void *, HINSTANCE, DWORD);
} DIWrapVtbl;

static HRESULT WINAPI dw_qi(void *p, REFIID riid, void **out)
{
    /* only IDirectInputA (and IUnknown) through us; anything else goes to the real object */
    static const GUID iid_dia = { 0x89521360, 0xaa8a, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
    if (guid_eq(riid, &g_iid_unknown) || guid_eq(riid, &iid_dia)) {
        InterlockedIncrement(&DW(p)->refs);
        *out = p;
        return S_OK;
    }
    return IDirectInput_QueryInterface(DW(p)->real, riid, out);
}
static ULONG WINAPI dw_addref(void *p) { return (ULONG)InterlockedIncrement(&DW(p)->refs); }
static ULONG WINAPI dw_release(void *p)
{
    LONG r = InterlockedDecrement(&DW(p)->refs);
    if (r == 0) {
        IDirectInput_Release(DW(p)->real);
        HeapFree(GetProcessHeap(), 0, p);
    }
    return (ULONG)r;
}

static HRESULT WINAPI dw_create(void *p, REFGUID g, LPDIRECTINPUTDEVICEA *out, LPUNKNOWN outer)
{
    int i;
    for (i = 0; i < NPADS; i++)
        if (guid_eq(g, &g_pad_guid[i])) {
            VPad *v = vpad_new(i);
            if (!v) return DIERR_OUTOFMEMORY;
            *out = (LPDIRECTINPUTDEVICEA)v;
            ilog("gamepad %d opened by the game", i + 1);
            return DI_OK;
        }
    return IDirectInput_CreateDevice(DW(p)->real, g, out, outer);
}

/* real devices: a joystick SDL has as a gamepad (same USB vendor and product) is left out */
struct EnumCtx { LPDIENUMDEVICESCALLBACKA cb; LPVOID ref; int stopped; };
static BOOL CALLBACK enum_real(LPCDIDEVICEINSTANCEA d, LPVOID ctx)
{
    struct EnumCtx *c = (struct EnumCtx *)ctx;
    if (GET_DIDEVICE_TYPE(d->dwDevType) == DIDEVTYPE_JOYSTICK) {
        WORD vid = LOWORD(d->guidProduct.Data1), pid = HIWORD(d->guidProduct.Data1);
        int i, hidden = 0;
        EnterCriticalSection(&g_cs);
        if (sdl_ready())
            for (i = 0; i < NPADS; i++)
                if (g_pad[i] && sdl.GetGamepadVendor(g_pad[i]) == vid && sdl.GetGamepadProduct(g_pad[i]) == pid) hidden = 1;
        LeaveCriticalSection(&g_cs);
        ilog("DirectInput joystick \"%s\" (vendor %04x, product %04x): %s", d->tszProductName, vid, pid,
             hidden ? "left out, it is an SDL gamepad" : "passed to the game");
        if (hidden) return DIENUM_CONTINUE;
    }
    if (c->cb(d, c->ref) == DIENUM_STOP) { c->stopped = 1; return DIENUM_STOP; }
    return DIENUM_CONTINUE;
}

static HRESULT WINAPI dw_enum(void *p, DWORD type, LPDIENUMDEVICESCALLBACKA cb, LPVOID ref, DWORD flags)
{
    struct EnumCtx c = { cb, ref, 0 };
    if (type == 0 || type == DIDEVTYPE_JOYSTICK) {
        int i;
        for (i = 0; i < NPADS; i++) {
            DIDEVICEINSTANCEA d;
            d.dwSize = sizeof d;
            pad_instance(i, &d);
            if (cb(&d, ref) == DIENUM_STOP) return DI_OK;
        }
        ilog("game lists joysticks: Gamepad 1 and 2 (SDL) first");
    }
    return IDirectInput_EnumDevices(DW(p)->real, type, enum_real, &c, flags);
}

static HRESULT WINAPI dw_status(void *p, REFGUID g)
{
    int i;
    for (i = 0; i < NPADS; i++) if (guid_eq(g, &g_pad_guid[i])) return DI_OK;
    return IDirectInput_GetDeviceStatus(DW(p)->real, g);
}
static HRESULT WINAPI dw_cpl(void *p, HWND w, DWORD f) { return IDirectInput_RunControlPanel(DW(p)->real, w, f); }
static HRESULT WINAPI dw_init(void *p, HINSTANCE i, DWORD v) { return IDirectInput_Initialize(DW(p)->real, i, v); }

static const DIWrapVtbl g_diwrap_vtbl = { dw_qi, dw_addref, dw_release, dw_create, dw_enum, dw_status, dw_cpl, dw_init };

/* The exe's DirectInputCreateA import points here on Windows NT (compat.cpp in glide2x.dll). */
HRESULT WINAPI nfs2input_DirectInputCreateA(HINSTANCE inst, DWORD ver, LPDIRECTINPUTA *out, LPUNKNOWN outer)
{
    HRESULT r;
    DIWrap *w;
    if (!g_real_create) {
        char path[MAX_PATH];
        UINT n = GetSystemDirectoryA(path, MAX_PATH - 16);
        HMODULE di;
        lstrcpyA(path + n, "\\dinput.dll");
        di = LoadLibraryA(path);
        if (di) g_real_create = (DirectInputCreateA_fn)GetProcAddress(di, "DirectInputCreateA");
        if (!g_real_create) { ilog("ERROR: %s not loaded", path); return DIERR_GENERIC; }
    }
    r = g_real_create(inst, ver, out, outer);
    ilog("DirectInputCreateA (version %lx) -> %08lx", ver, (unsigned long)r);
    if (FAILED(r) || !out || !*out) return r;
    w = (DIWrap *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *w);
    if (!w) return r;                   /* the game still gets a working DirectInput, without gamepads */
    w->lpVtbl = &g_diwrap_vtbl;
    w->refs = 1;
    w->real = *out;
    *out = (LPDIRECTINPUTA)w;
    EnterCriticalSection(&g_cs);
    sdl_ready();
    LeaveCriticalSection(&g_cs);
    return r;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        char *s;
        HMODULE pin;
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&g_cs);
        /* never unloaded: the game keeps our objects until it exits */
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           (LPCSTR)(void *)nfs2input_DirectInputCreateA, &pin);
        QueryPerformanceFrequency(&g_qpf);
        QueryPerformanceCounter(&g_qpc0);
        GetModuleFileNameA(inst, g_dir, sizeof g_dir);
        s = strrchr(g_dir, '\\');
        if (s) s[1] = 0;
        if (NFS2_DEBUG) {
            char path[MAX_PATH], pc[64];
            DWORD n = sizeof pc;
            SYSTEMTIME st;
            _snprintf(path, sizeof path, "%slogs", g_dir);
            CreateDirectoryA(path, NULL);
            _snprintf(path, sizeof path, "%slogs\\nfs2input.log", g_dir);
            g_logf = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            GetLocalTime(&st);
            if (!GetComputerNameA(pc, &n)) lstrcpyA(pc, "?");
            ilog("==== nfs2input.dll (SDL3 gamepads) " NFS2_VERSION_LINE "  %04d-%02d-%02d %02d:%02d:%02d, pc %s", st.wYear, st.wMonth,
                 st.wDay, st.wHour, st.wMinute, st.wSecond, pc);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        /* no SDL calls here: the loader lock is held */
        if (g_logf != INVALID_HANDLE_VALUE) CloseHandle(g_logf);
        g_logf = INVALID_HANDLE_VALUE;
        (void)reserved;
    }
    return TRUE;
}
