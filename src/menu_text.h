// The options menu's own text (Release 9). Every word our pages show is here and nowhere else.
//
// Translations: our text is English. To add a language, copy g_mt_en to a new table (for example
// g_mt_ger) with every line translated, in the same order, and put it in g_mt_lang at the game's index for
// that language (the order of the game's own TEXT files: 0 English, 1 German, 2 French, 3 Spanish,
// 4 Italian, 5 Swedish). A language left at 0 shows English. Keep each line short enough to fit beside its
// value on the 640x480 page (about 20 characters for a label).
#ifndef ULT_MENU_TEXT_H
#define ULT_MENU_TEXT_H

// how a line is drawn (the game's own styles, from its TEXT records)
enum { MK_TITLE, MK_LABEL, MK_VALUE, MK_DONE, MK_CANCEL };

enum {
    // the graphics page: our items after the game's own
    MT_GFX_DISPLAY, MT_GFX_PICTURE, MT_GFX_WORLD,
    // page titles
    MT_T_DISPLAY, MT_T_PICTURE, MT_T_WORLD,
    // the two buttons at the foot of our pages
    MT_DONE, MT_CANCEL,
    // settings (values are the game's own "off" and "on", or numbers)
    MT_FRAME_LIMIT, MT_HUD_SCALE, MT_MIRROR_DROP,
    MT_CRT, MT_INT_SCALE, MT_ANISO, MT_FOV,
    MT_DRAW_DIST, MT_TRACK_DETAIL, MT_CAR_DETAIL, MT_MIRROR_DETAIL, MT_MIRROR_DIST, MT_FOG,
    MT_RUMBLE,
    // display (through apply and the countdown)
    MT_SCREEN, MT_V_FULL, MT_V_WINDOW, MT_WIN_SIZE, MT_WIDESCREEN, MT_RENDER_H, MT_V_NATIVE, MT_VSYNC, MT_V_VARIABLE,
    MT_APPLY,
    MT_T_KEEP, MT_COUNTDOWN, MT_KEEP, MT_REVERT,
    MT_FAILED,
    // the location page
    MT_NIGHT,
    MT_COUNT
};

static const struct { unsigned char kind; const char *en; } g_mt_def[MT_COUNT] = {
    { MK_LABEL, "display" },
    { MK_LABEL, "picture" },
    { MK_LABEL, "world detail" },
    { MK_TITLE, "DISPLAY" },
    { MK_TITLE, "PICTURE" },
    { MK_TITLE, "WORLD DETAIL" },
    { MK_DONE, "DONE" },
    { MK_CANCEL, "CANCEL" },
    { MK_LABEL, "frame limit" },
    { MK_LABEL, "HUD size" },
    { MK_LABEL, "mirror below HUD" },
    { MK_LABEL, "CRT filter" },
    { MK_LABEL, "whole pixels" },
    { MK_LABEL, "anisotropic filter" },
    { MK_LABEL, "field of view" },
    { MK_LABEL, "draw distance" },
    { MK_LABEL, "track detail" },
    { MK_LABEL, "AI car detail" },
    { MK_LABEL, "mirror detail" },
    { MK_LABEL, "mirror distance" },
    { MK_LABEL, "fog" },
    { MK_LABEL, "rumble" },
    { MK_LABEL, "screen" },
    { MK_VALUE, "full screen" },
    { MK_VALUE, "window" },
    { MK_LABEL, "window size" },
    { MK_LABEL, "widescreen" },
    { MK_LABEL, "render height" },
    { MK_VALUE, "native" },
    { MK_LABEL, "vsync" },
    { MK_VALUE, "variable" },
    { MK_LABEL, "apply" },
    { MK_TITLE, "KEEP THESE SETTINGS?" },
    { MK_LABEL, "back in %d seconds" },     // %d: the seconds left
    { MK_DONE, "keep" },
    { MK_CANCEL, "revert" },
    { MK_VALUE, "that display setting could not be used" },
    { MK_LABEL, "night" },
};

// translations: one table per language, same order as g_mt_def (none yet)
static const char *const *const g_mt_lang[6] = { 0, 0, 0, 0, 0, 0 };

#endif
