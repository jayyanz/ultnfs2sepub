// DLL entry. Keeps DllMain minimal (no other DLLs loaded here); the real Glide DLL is loaded
// on the game's first Glide call (glide_pass.cpp).
#include "common.h"

HMODULE g_self;

extern "C" BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = (HMODULE)inst;
        DisableThreadLibraryCalls(inst);
        ult_log_init();
        DWORD v = GetVersion();
        ult_log("attach %s, Windows %lu.%lu %s, process %lu", ULT_VERSION,
                (unsigned long)(v & 0xff), (unsigned long)((v >> 8) & 0xff),
                (v & 0x80000000) ? "(9x)" : "(NT)", (unsigned long)GetCurrentProcessId());
        ult_check_exe();     // first load: before the game takes the screen
        ult_compat_apply();  // first load is the game's Glide detection, before its memory and disk checks
    } else if (reason == DLL_PROCESS_DETACH) {
        ult_glide_report();
        ult_log("detach (%s)", reserved ? "process exit" : "FreeLibrary");
    }
    return TRUE;
}
