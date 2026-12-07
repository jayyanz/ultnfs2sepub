/* The options menu's settings (Release 9), shared by glide2x.dll (the menu pages, C++) and nfs2glide.dll
 * (the settings themselves, C). glide2x.dll calls nfs2glide.dll's export
 *     int nfs2glide_setting(int id, int op, int value)
 * looked up by name; Windows NT only (the menu is not added on Windows 9x). Values are whole numbers:
 * on/off 0 or 1, distances and scales in hundredths (DrawDistance 2.0 is 200). */
#ifndef ULT_MENU_SETTINGS_H
#define ULT_MENU_SETTINGS_H

enum {
    /* display: through Apply and the "Keep these settings?" countdown */
    MS_WINDOWED,        /* Windowed: 0 borderless full screen, 1 a window */
    MS_WINDOW_W,        /* Width (the window's client width; Height is three quarters of it) */
    MS_WIDESCREEN,      /* Widescreen 0 or 1 */
    MS_RENDER_H,        /* RenderHeight: 0 the screen's, or 480 and up */
    MS_VSYNC,           /* VSync 0, 1, 2 */
    /* applied at once */
    MS_FRAME_LIMIT,     /* FrameLimit 60 or 64 */
    MS_HUD_SCALE,       /* HudScale, hundredths */
    MS_MIRROR_DROP,     /* MirrorBelowHud 0 or 1 (from the next race) */
    MS_CRT,             /* CRT 0 or 1 */
    MS_INT_SCALE,       /* IntegerScale 0 or 1 */
    MS_ANISO,           /* Anisotropic 0, 2 to 16 */
    MS_FOV,             /* FieldOfView 70 to 110 */
    MS_DRAW_DIST,       /* DrawDistance, hundredths, 100 to 200 */
    MS_TRACK_DETAIL,    /* TrackDetail 0 or 1 */
    MS_CAR_DETAIL,      /* CarDetail 0 or 1 */
    MS_MIRROR_DETAIL,   /* MirrorDetail 0 or 1 */
    MS_MIRROR_DIST,     /* MirrorDistance, hundredths, 100 to 1000 */
    MS_FOG,             /* Fog 0 or 1 */
    MS_NIGHT,           /* Night 0 or 1: races at night (the location page; read at race load) */
    MS_COCKPIT_43,      /* CockpitView: 0 cropped, 1 4:3 (the cockpit view in use, set by the camera cycle) */
    MS_COUNT
};

enum {
    MSO_GET,            /* the value in force */
    MSO_SET,            /* set and apply now; returns the value in force afterwards */
    MSO_SAVE,           /* write the value in force to nfs2glide.ini; returns 1 if written */
    MSO_DEFAULT,        /* the default value */
    MSO_DESKTOP_H       /* (id ignored) the desktop's height, for the render height and window size lists */
};

#endif
