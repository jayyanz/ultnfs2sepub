// Night driving: hold N while a race loads, as in the software version.
//
// Night is Glide table fog with the software version's night curve and colour, a black sky
// without clouds, and the shortest view distance. The game sets its own per-track table fog
// through a second set of Glide pointers; on a night race those three fog pointers are pointed
// here, so whatever the game asks for, the driver gets the night fog. By day nothing is changed.
// After the race the pointers, the game's own fog, the view distance and the horizon display go
// back to what they were (the software version keeps the shortest view distance; we do not).
#include "common.h"
#include "game.h"

// ---- game addresses ----
#define G_KEY_N       0x4d9141u   // key table 0x4d9110 + scan code 0x31: 1 while N is held
#define G_FOGP_COLOUR 0x50870cu   // the game's grFogColorValue pointer (second Glide loader)
#define G_FOGP_TABLE  0x508714u   // grFogTable
#define G_FOGP_MODE   0x508718u   // grFogMode
#define G_FOG_TABLES  0x4ea440u   // the game's 20 fog tables, 64 bytes each
#define G_FOG_CUR_TAB 0x4d3074u   // the game's current table number (-1 = none sent)
#define G_FOG_CUR_COL 0x4d3078u   // the game's current fog colour (0 = none sent)
#define G_HRZ_DISPLAY 0x4ec9b8u   // horizon display on (player's setting, copied to options at race end)
#define G_HRZ_BLACK   0x4ec910u   // black horizon (from the track's horizon file)
#define G_HRZ_BACK    0x4ed1bcu   // background colour, 4 bytes (from the track's horizon file)
#define G_VIEWDIST    0x50f570u   // view distance step: 0 far, 1, 2 shortest
#define G_VIEWAPPLY   0x444ad0u   // applies the view distance step (no arguments)
#define G_REPLAY      0x50ffe4u   // 2 while a replay is loaded and played, 0 for a race (set by the front end)

#define GR_FOG_WITH_TABLE 2
#define NIGHT_COLOUR 0xff0a0a0au   // ARGB (10, 10, 10), the software version's night fade colour

// The software version's night curve at Glide's 64 fog table positions. Glide w is the distance in
// world units; the software curve is indexed by its depth sort bucket, 2 * (distance + 10), so the
// fade runs from about 19 units to near black by about 140. Computed from the software version's night
// curve (analysis tool not in the public repository); checked by tests/game/night_test.py.
static const u8 night_table[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,  16,  32,  80, 112, 143, 159, 175, 191, 207, 207, 223, 239, 239, 239,
    239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239,
    239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239, 239
};

typedef void (__stdcall *fog1_t)(u32);

static int g_night;              // 1 from the N check until race end
int g_rpy_night;                 // the replay in replay.rpy is of a night race: the last race's, or a saved
                                 // replay's from its side file (Release 9, menu.cpp)
extern "C" int ult_menu_night(void);   // menu.cpp: the location page's night setting (0 without the menu)
static int g_fog_on;             // our fog functions are in the game's pointers
static int g_settings_saved;     // view distance and horizon display saved at race set-up
static u32 g_saved_colour, g_saved_table, g_saved_mode;
static u32 g_user_view, g_user_hrz;
#ifdef ULT_DEBUG
static u32 g_fog_calls[3];
#endif

// ---- the game's fog calls on a night race ----
static void __stdcall night_fog_colour(u32)
{
#ifdef ULT_DEBUG
    g_fog_calls[0]++;
#endif
    ((fog1_t)g_saved_colour)(NIGHT_COLOUR);
}
static void __stdcall night_fog_table(u32)
{
#ifdef ULT_DEBUG
    g_fog_calls[1]++;
#endif
    ((fog1_t)g_saved_table)((u32)night_table);
}
static void __stdcall night_fog_mode(u32)
{
#ifdef ULT_DEBUG
    g_fog_calls[2]++;
#endif
    ((fog1_t)g_saved_mode)(GR_FOG_WITH_TABLE);
}

static void fog_install(void)
{
    if (g_fog_on) return;
    u32 c = GAME_U32(G_FOGP_COLOUR), t = GAME_U32(G_FOGP_TABLE), m = GAME_U32(G_FOGP_MODE);
    if (!c || !t || !m) { ult_log("night: game fog pointers not set (%08x %08x %08x); no night fog", c, t, m); return; }
    g_saved_colour = c; g_saved_table = t; g_saved_mode = m;
    GAME_U32(G_FOGP_COLOUR) = (u32)night_fog_colour;
    GAME_U32(G_FOGP_TABLE) = (u32)night_fog_table;
    GAME_U32(G_FOGP_MODE) = (u32)night_fog_mode;
    g_fog_on = 1;
#ifdef ULT_DEBUG
    g_fog_calls[0] = g_fog_calls[1] = g_fog_calls[2] = 0;
#endif
}

// Puts the game's pointers back and sends the game's own current fog, so the driver holds what
// it would have after a day race.
static void fog_remove(void)
{
    if (!g_fog_on) return;
    GAME_U32(G_FOGP_COLOUR) = g_saved_colour;
    GAME_U32(G_FOGP_TABLE) = g_saved_table;
    GAME_U32(G_FOGP_MODE) = g_saved_mode;
    g_fog_on = 0;
    int tab = GAME_I32(G_FOG_CUR_TAB);
    if (tab >= 0) {
        if (tab > 19) tab = 19;
        ((fog1_t)g_saved_table)(G_FOG_TABLES + 64 * (u32)tab);
    }
    u32 col = GAME_U32(G_FOG_CUR_COL);
    if (col) ((fog1_t)g_saved_colour)(col);
#ifdef ULT_DEBUG
    ult_log("night: fog back to the game's own (table %d, colour %08x); night fog calls: colour %lu, table %lu, mode %lu",
            GAME_I32(G_FOG_CUR_TAB), col, (unsigned long)g_fog_calls[0], (unsigned long)g_fog_calls[1],
            (unsigned long)g_fog_calls[2]);
#endif
}

// After the horizon file is loaded (the software version's moment for the N check), before the
// game's own fog is set up for the race.
extern "C" void ult_night_after_horizon(void)
{
    ULT_WHERE("night check");
    if (g_night) {                 // a race that never reached race end: tidy up first
        ult_night_race_end();
        ULT_WHERE("night check");
    }
    // A replay of a night race is shown at night; N held also works. Release 9: night can also be set on
    // the location page, and a saved replay keeps its night state in a side file (menu.cpp), so a
    // replay viewed after a restart is right too. A restart does not reload the track, so it keeps the
    // race as it was.
    int replay = GAME_U32(G_REPLAY) != 0;
    int held = GAME_U8(G_KEY_N) != 0;
#ifdef ULT_DEBUG
    // Test aid (debug builds only): ULTNFS2SE_NIGHT=1 in the environment makes every race a night
    // race, as if N were held, so automated runs need not hold a key through loading.
    {
        char v[4];
        if (!held && GetEnvironmentVariableA("ULTNFS2SE_NIGHT", v, sizeof v) == 1 && v[0] == '1') {
            held = 1;
            ult_log("night: ULTNFS2SE_NIGHT=1 (debug test aid), treated as N held");
        }
    }
#endif
    int menu = !replay && ult_menu_night();
    int night = held || menu || (replay && g_rpy_night);
    if (!replay) g_rpy_night = held || menu;
    if (night) {
        g_night = 1;
        fog_install();
        // black sky from the horizon file's own black-horizon setting, as the software version does
        GAME_U32(G_HRZ_BLACK) = 1;
        GAME_U32(G_HRZ_BACK) = 0;
        ult_log(held ? (replay ? "night: N held, night replay" : "night: N held, night race")
                     : menu ? "night: night race (location page)" : "night: replay of a night race, night");
    }
    ULT_WHERE(0);
}

// Race set-up, after the game has applied the player's view distance and horizon display.
void ult_night_race_setup(void)
{
    g_settings_saved = 0;
    if (!g_night) return;
    g_user_view = GAME_U32(G_VIEWDIST);
    g_user_hrz = GAME_U32(G_HRZ_DISPLAY);
    g_settings_saved = 1;
    GAME_U32(G_HRZ_DISPLAY) = 0;           // no horizon picture: black sky, no clouds
    GAME_U32(G_VIEWDIST) = 2;              // shortest view distance
    ult_wcall(G_VIEWAPPLY, 0, 0, 0, 0);
    ult_log("night: view distance %lu -> 2, horizon display %lu -> 0 for this race",
            (unsigned long)g_user_view, (unsigned long)g_user_hrz);
}

// Race end, before the game copies the view distance and horizon display into its saved options.
// Called from the race teardown (every race, split screen included) and again from the cockpit
// unload (one-player races only), where it has nothing left to do.
extern "C" void ult_night_race_end(void)
{
    if (!g_night) return;
    ULT_WHERE("night race end");
    fog_remove();
    if (g_settings_saved) {
        GAME_U32(G_VIEWDIST) = g_user_view;
        GAME_U32(G_HRZ_DISPLAY) = g_user_hrz;
        g_settings_saved = 0;
        ult_log("night: race end, view distance %lu and horizon display %lu restored",
                (unsigned long)g_user_view, (unsigned long)g_user_hrz);
    }
    g_night = 0;
    ULT_WHERE(0);
}

#ifdef ULT_DEBUG
// Debug: how far away the 3D drawn at night is, as Glide w (1 / oow), in one frame every
// 300 frames. 2D (oow 1.0) is left out.
static const int w_edge[8] = { 16, 32, 58, 100, 200, 300, 600, 0x7fffffff };
static u32 g_w_count[8], g_w_frames, g_w_on;
static int g_w_max;
void ult_night_tri(u32 a, u32 b, u32 c)
{
    if (!g_w_on) return;
    const u32 v[3] = { a, b, c };
    for (int k = 0; k < 3; k++) {
        float oow = *(const float *)(v[k] + 0x20);
        if (!(oow > 0.0f) || oow >= 0.999f) continue;
        int w = (int)(1.0f / oow);
        if (w > g_w_max) g_w_max = w;
        int i = 0;
        while (w >= w_edge[i]) i++;
        g_w_count[i]++;
    }
}
void ult_night_frame(void)
{
    if (g_w_on) {
        g_w_on = 0;
        ult_log("night: w in one frame (vertices): <16 %lu, 16-32 %lu, 32-58 %lu, 58-100 %lu, 100-200 %lu, "
                "200-300 %lu, 300-600 %lu, 600+ %lu; largest w %d", (unsigned long)g_w_count[0],
                (unsigned long)g_w_count[1], (unsigned long)g_w_count[2], (unsigned long)g_w_count[3],
                (unsigned long)g_w_count[4], (unsigned long)g_w_count[5], (unsigned long)g_w_count[6],
                (unsigned long)g_w_count[7], g_w_max);
    }
    if (!g_night || !g_settings_saved) { g_w_frames = 0; return; }
    if (++g_w_frames % 300 == 0) {
        for (int i = 0; i < 8; i++) g_w_count[i] = 0;
        g_w_max = 0;
        g_w_on = 1;
    }
}
#endif

// "call 0x42ce30" (horizon file loader) -> call here
volatile u32 g_fn_hrz_load = 0x42ce30;
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_night_hrz_entry\n"
    "_ult_night_hrz_entry:\n"
    "    call dword ptr [_g_fn_hrz_load]\n"
    "    pushad\n"
    "    call _ult_night_after_horizon\n"
    "    popad\n"
    "    ret\n"
    ".att_syntax\n");

// Race teardown: "call 0x4579e0", which reaches the cockpit unload only in one-player races ->
// night race end first, then the original call.
volatile u32 g_fn_race_unload = 0x4579e0;
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_night_end_entry\n"
    "_ult_night_end_entry:\n"
    "    pushad\n"
    "    call _ult_night_race_end\n"
    "    popad\n"
    "    jmp dword ptr [_g_fn_race_unload]\n"
    ".att_syntax\n");

#ifdef ULT_TEST
extern "C" const u8 *__stdcall ult_test_night_table(void) { return night_table; }
#endif
