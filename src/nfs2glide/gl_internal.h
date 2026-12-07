/*
 * nfs2glide.dll (ultnfs2se) - Glide 2.x on Direct3D 11, for NFS II SE on Windows 11.
 * Ported from jayyanz's ultnbalive98 glide2x (NBA Live 98), 30 Oct 2026.
 * Internal header shared by gl_api.c (Glide API, state, batching) and
 * gl_d3d.c (device, shaders, render targets, LFB, presentation).
 */
#ifndef GL_INTERNAL_H
#define GL_INTERNAL_H

#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdint.h>
#include <stdio.h>
#ifdef ULT_DEBUG
#define NFS2_DEBUG 1
#else
#define NFS2_DEBUG 0
#endif
#ifndef NFS2_VERSION_LINE
#define NFS2_VERSION_LINE "dev"
#endif

#define GAPI __stdcall
typedef int FxBool;
typedef uint32_t FxU32;
typedef int32_t FxI32;
typedef uint16_t FxU16;
typedef uint8_t FxU8;
typedef float FxFloat;

/* ---- Glide 2 constants used here --------------------------------------- */
#define GLIDE_NUM_TMU 3

/* combine functions */
#define GR_COMBINE_FUNCTION_ZERO 0x0
#define GR_COMBINE_FUNCTION_LOCAL 0x1
#define GR_COMBINE_FUNCTION_LOCAL_ALPHA 0x2
#define GR_COMBINE_FUNCTION_SCALE_OTHER 0x3
#define GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL 0x4
#define GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA 0x5
#define GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL 0x6
#define GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL 0x7
#define GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA 0x8
#define GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL 0x9
#define GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL_ALPHA 0x10

/* buffers */
#define GR_BUFFER_FRONTBUFFER 0
#define GR_BUFFER_BACKBUFFER 1
#define GR_BUFFER_AUXBUFFER 2

/* depth buffer modes */
#define GR_DEPTHBUFFER_DISABLE 0
#define GR_DEPTHBUFFER_ZBUFFER 1
#define GR_DEPTHBUFFER_WBUFFER 2
#define GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS 3
#define GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS 4

/* cmp */
#define GR_CMP_NEVER 0
#define GR_CMP_ALWAYS 7

/* cull */
#define GR_CULL_DISABLE 0
#define GR_CULL_NEGATIVE 1
#define GR_CULL_POSITIVE 2

/* lfb */
#define GR_LFB_READ_ONLY 0
#define GR_LFB_WRITE_ONLY 1
#define GR_LFBWRITEMODE_565 0x0
#define GR_LFBWRITEMODE_555 0x1
#define GR_LFBWRITEMODE_1555 0x2
#define GR_LFBWRITEMODE_888 0x4
#define GR_LFBWRITEMODE_8888 0x5
#define GR_LFBWRITEMODE_565_DEPTH 0xc
#define GR_LFBWRITEMODE_555_DEPTH 0xd
#define GR_LFBWRITEMODE_1555_DEPTH 0xe
#define GR_LFBWRITEMODE_ZA16 0xf
#define GR_LFBWRITEMODE_ANY 0xff
#define GR_ORIGIN_UPPER_LEFT 0
#define GR_ORIGIN_LOWER_LEFT 1

/* textures */
#define GR_TEXFMT_RGB_332 0x0
#define GR_TEXFMT_YIQ_422 0x1
#define GR_TEXFMT_ALPHA_8 0x2
#define GR_TEXFMT_INTENSITY_8 0x3
#define GR_TEXFMT_ALPHA_INTENSITY_44 0x4
#define GR_TEXFMT_P_8 0x5
#define GR_TEXFMT_ARGB_8332 0x8
#define GR_TEXFMT_AYIQ_8422 0x9
#define GR_TEXFMT_RGB_565 0xa
#define GR_TEXFMT_ARGB_1555 0xb
#define GR_TEXFMT_ARGB_4444 0xc
#define GR_TEXFMT_ALPHA_INTENSITY_88 0xd
#define GR_TEXFMT_AP_88 0xe
#define GR_TEXTABLE_NCC0 0x0
#define GR_TEXTABLE_NCC1 0x1
#define GR_TEXTABLE_PALETTE 0x2
#define GR_MIPMAP_DISABLE 0x0
#define GR_TEXTUREFILTER_POINT_SAMPLED 0x0
#define GR_TEXTURECLAMP_WRAP 0x0
#define GR_TEXTURECLAMP_CLAMP 0x1

/* ---- Glide 2 structures ------------------------------------------------ */
typedef struct { float sow, tow, oow; } GrTmuVertex;
typedef struct {
    float x, y, z;
    float r, g, b;
    float ooz;
    float a;
    float oow;
    GrTmuVertex tmuvtx[GLIDE_NUM_TMU];
} GrVertex;

typedef struct {
    FxI32 smallLod, largeLod, aspectRatio, format;
    void *data;
} GrTexInfo;

typedef struct {
    FxI32 size;
    void *lfbPtr;
    FxU32 strideInBytes;
    FxI32 writeMode;
    FxI32 origin;
} GrLfbInfo_t;

typedef struct { FxI32 tmuRev, tmuRam; } GrTMUConfig_t;
typedef struct {
    FxI32 fbRam, fbiRev, nTexelfx;
    FxBool sliDetect;
    GrTMUConfig_t tmuConfig[GLIDE_NUM_TMU];
} GrVoodooConfig_t;
typedef struct {
    FxI32 num_sst;
    struct {
        FxI32 type;
        union { GrVoodooConfig_t VoodooConfig; FxU8 pad[64]; } sstBoard;
    } SSTs[4];
} GrHwConfiguration;

/* ---- our state -------------------------------------------------------- */
#define FB_W 640
#define FB_H 480
#define TMU_MEM_SIZE (16u * 1024u * 1024u)   /* emulated texture memory per TMU */
#define NUM_TMUS 2

/* GPU vertex (what we upload) */
typedef struct {
    float x, y, ooz, oow;   /* Glide screen space */
    float r, g, b, a;       /* 0..255 */
    float s0, t0, s1, t1;   /* sow, tow per TMU (already /w) */
    float oow0, oow1;       /* per-TMU oow (for perspective) */
    float bias;             /* depth bias level */
    float pal0, pal1;       /* palette atlas rows */
    float pad;
    float cl[4];            /* TMU0 s/t bounds (Glide units) for 2D sprites; huge = no clamp (hud_clamp) */
} GVtx;

/* per-draw constants (must match cbuffer in shader) */
typedef struct {
    float vp[4];            /* 2/640, -2/480, 0, 0 */
    uint32_t cc[4];         /* color combine: func, factor, local, other */
    uint32_t ac[4];         /* alpha combine: func, factor, local, other */
    uint32_t inv[4];        /* color invert, alpha invert, depth mode, fog mode */
    uint32_t t0c[4];        /* tmu0: rgb func, rgb factor, a func, a factor */
    uint32_t t1c[4];        /* tmu1 */
    uint32_t tinv[4];       /* tmu0 rgb inv, tmu0 a inv, tmu1 rgb inv, tmu1 a inv */
    uint32_t tex0[4];       /* kind (0 none, 1 rgba, 2 p8, 3 ap88), width, height, levels */
    uint32_t tex1[4];
    uint32_t tsamp[4];      /* tmu0 filter, tmu0 mipmode, tmu1 filter, tmu1 mipmode */
    uint32_t tclamp[4];     /* tmu0 s, t, tmu1 s, t (1 = clamp) */
    float stScale[4];       /* tmu0 su, tv, tmu1 su, tv */
    float lodBias[4];       /* tmu0, tmu1 */
    float constColor[4];    /* 0..1 */
    uint32_t at[4];         /* alpha func, alpha ref, chroma enable, chroma key rgb */
    float fogColor[4];
    float misc[4];          /* depth bias scale, unused */
    float fogTab[64];       /* Glide fog table, 0..1 (grFogTable), indexed from w in the shader */
} GCB;

/* emulated TMU memory and texture cache */
typedef struct TexEntry {
    int tmu;
    FxU32 addr, size;
    FxI32 smallLod, largeLod, aspect, format;
    int width, height, levels, kind;
    ID3D11Texture2D *tex;
    ID3D11ShaderResourceView *srv;
    uint32_t last_used;
    int valid;
} TexEntry;

/* HUD placement (layers 2 to 4): a piece of the HUD keeps its 640x480 layout around an anchor;
 * hud_map_x/y give where a 640x480 point goes (Glide units of the render target) */
typedef struct { float ax, ay; int edge; int bar; float shift, base; } HudAnchor;   /* base: top of the player's half (split screen) */
/* edge: 0 centred (the 4:3 box), -1 left, 1 right, 2 the top bar (across the whole width; bar 1 a panel,
 * stretched with its box, bar 2 a picture or text, moved with its box by shift), 3 under the bar's right
 * end (the mirror box) */
float hud_map_x(const HudAnchor *a, float x);
float hud_map_y(const HudAnchor *a, float y);
void hud_anchor_for(float cx, float cy, HudAnchor *a);

typedef struct {
    /* config */
    int cfg_width, cfg_height, cfg_windowed, cfg_vsync, cfg_linear, cfg_cull_invert;
    int cfg_fps_limit, cfg_log, cfg_dump_frame, cfg_menu_linear, cfg_fog;
    int cfg_hud_clamp;      /* HUD pictures sampled inside their own rectangle (hud_clamp in gl_api.c) */
    int cfg_night;          /* Night (Release 9): races at night, set on the location page */
    int safe_mode;          /* Shift held at start: default display settings this run (Release 9) */
    int cfg_wide;           /* Widescreen=1 (default): Hor+ on screens and windows wider than 4:3 */
    float cfg_hud_scale;    /* HudScale (default 1.0): size of the HUD, each piece towards its own anchor */
    int cfg_ck43;           /* CockpitView=4:3: the cockpit view drawn 4:3 in the centred box (other views wide);
                             * cropped (the default): across the whole width, the dash cropped at the bottom */
    int cfg_mirror_drop;    /* MirrorBelowHud (default 1): cockpit mirror placed per car below the top bar when wide; 0: as the art */
    int cfg_ck_raise;       /* CockpitRaise (percent, default 100): eye position in the widescreen cockpit. 0: the
                             * art from the screen top (it drops down); 100: raised until its horizon is at the
                             * 4:3 height (more dash shown, the top cut off). The view's horizon moves with it */
    int sync_interval, own_pacing;         /* vsync interval per game frame; own 60 fps pacing on */
    int cfg_render_h;                      /* RenderHeight: internal height (0 = the screen's) */
    int cfg_aniso;                         /* Anisotropic: 0 off, or 2 to 16 samples */
    int cfg_fov;                           /* FieldOfView: 70 to 110 degrees across 4:3, 90 the game's */
    int cfg_track_detail, cfg_car_detail;  /* TrackDetail, CarDetail (Release 8): 0 the game's, 1 full at every distance */
    int cfg_draw_distance;                 /* DrawDistance (Release 8) in hundredths, 100 to 200 (the game's 500 units times it), one player */
    int cfg_mirror_detail;                 /* MirrorDetail (Release 8): 0 the game's (always low), 1 as the main view's track detail */
    uint32_t fog_mode_game;                /* the fog mode the game last set (Fog=0 draws none) */
    int cfg_mirror_distance;               /* MirrorDistance (Release 8) in hundredths, 100 to 1000 (the game's 100 units times it) */
    int cfg_crt, cfg_int_scale;            /* CRT filter on; IntegerScale: whole multiples only */
    float crt_p[12];                       /* CRT values: mask, scan, beam min, beam max, boost, gamma in, out, layout (-1 by screen), filter */
    int tearing_ok;                        /* the swap chain allows tearing (VSync=0 and 2 present without waiting) */
    int display_hz;                        /* the monitor's refresh rate when the screen opened (0 unknown) */
    float cfg_gamma;

    /* window / device */
    HWND hwnd;
    int open;
    int out_w, out_h;               /* swap chain size */
    int rt_w, rt_h;                 /* internal render target size (4:3, or the output's own shape when wide) */
    int view_x, view_y, view_w, view_h;   /* the 4:3 picture on the output */
    float sx, sy;                   /* Glide pixels -> RT pixels */
    /* Widescreen (Hor+). wide: the render target has the output's shape, wider than 4:3. The main 3D
     * view (layer 1, told by our glide2x.dll) fills its whole width; everything else is drawn in the
     * centred 4:3 box: box_x, box_w in render pixels, or in Glide x units x' = box_off + x * box_k. */
    int wide, box_x, box_w;
    float box_k, box_off;
    int sprite;                     /* glide2x.dll is drawing one of the game's screen quads (weather) */
    int f43;                        /* this frame is the 4:3 cockpit view (CockpitView=4:3): everything in the 4:3 box */
    int view_3d;                    /* a triangle in depth has been drawn in the current main view */
    int layer;                      /* told by glide2x.dll: 0 menus and other 2D (in the box), 1 the main 3D view
                                     * (full width), 2 mirror view, 3 HUD, 4 map (anchored, HudScale), 5 the
                                     * cockpit (dash, wheel, needles, its mirror): uniform, the 640 units across
                                     * the whole width, so y' = ck_oy + y * ck_s (the lower part runs off the bottom) */
    float ck_s, ck_oy;              /* cockpit drop-down: scale (1 / box_k) and offset in Glide y units */
    int hud_split;                  /* split screen: each player's HUD is placed within their half (y 0..240, 240..480) */
    int ck_frame;                   /* this frame has the dropped-down cockpit (set with ck_main, cleared at swap) */
    int ck_main;                    /* the main view is drawn behind the dropped-down cockpit: its clip window
                                     * (the game's cockpit window) is placed like the art */
    int shadow_ck[2];               /* the LFB shadow was last read back through the cockpit mapping */
    int frame_wide, shown_wide;     /* the main view was drawn in the frame being built / last shown */

    /* Glide state */
    int render_buffer;              /* 0 front, 1 back */
    GCB cb;                         /* shader constants for pending state */
    int cull_mode;
    int depth_mode, depth_func, depth_mask;
    int blend_rgb_sf, blend_rgb_df, blend_a_sf, blend_a_df;
    int color_mask_rgb, color_mask_a;
    int clip[4];                    /* minx, miny, maxx, maxy */
    float gamma;
    FxU32 const_color;
    int tex_filter_min[NUM_TMUS], tex_filter_mag[NUM_TMUS];
    int tex_clamp_s[NUM_TMUS], tex_clamp_t[NUM_TMUS];
    int tex_mipmode[NUM_TMUS];
    float tex_lodbias[NUM_TMUS];
    TexEntry *bound[NUM_TMUS];
    int pal_row[NUM_TMUS];
    FxU32 palette[NUM_TMUS][256];
    int palette_dirty[NUM_TMUS];
    int dirty;                      /* render state changed since last batch */

    /* emulated texture memory */
    uint8_t *tmu_mem[NUM_TMUS];

    /* LFB */
    uint16_t *shadow[2];            /* 640x480 RGB565 per colour buffer */
    int gpu_newer[2];               /* GPU render target has content not in shadow */
    int lock_count;
    int lock_write_buffer, lock_write_mode;
    void *lock_conv;                /* scratch for non-565 write modes */
    int front_dirty;                /* front buffer changed, not yet presented */
    double last_present_ms;
    double last_swap_ms;

    /* stats */
    uint32_t frame;
    uint32_t draws, tris;
    int snap_seen;
} GState;

extern GState G;
/* HUD anchoring runs only in widescreen or with a HudScale other than 1, so the 4:3 picture keeps
   the exact v4.1 path */
static inline int hud_wide(void) { return G.wide && !G.f43; }   /* the HUD laid out across a wide picture */
static inline int hud_active(void) { return G.layer >= 2 && G.layer <= 4 && (hud_wide() || G.cfg_hud_scale != 1.0f); }
static inline int ck_active(void) { return G.layer == 5 && G.wide; }
/* LFB copies (the cockpit mirror) go through the cockpit mapping while the drop-down is on: the game saves the
 * forward view under the mirror between views (layer 0), so any LFB copy outside the HUD in such a frame */
static inline int lfb_ck(void) { return G.wide && (G.layer == 5 || (G.ck_frame && G.layer <= 1)); }
extern CRITICAL_SECTION g_lock;

/* logging */
void glog(const char *fmt, ...);
void gl_dir_w(wchar_t *out, int n);           /* this DLL's folder, with a trailing backslash */
int  shot_wanted(HWND hwnd);                  /* gl_shot.c: Page Down pressed */
struct ID3D11Device; struct ID3D11DeviceContext; struct ID3D11Texture2D;
void shot_take(struct ID3D11Device *dev, struct ID3D11DeviceContext *ctx, struct ID3D11Texture2D *bb, int x, int y, int w, int h);
double gnow_ms(void);

/* backend (gl_d3d.c) */
int  d3d_open(HWND hwnd);
void d3d_close(void);
void d3d_flush(void);
void d3d_add_tris(const GVtx *v, int nverts);       /* multiple of 3 */
void d3d_state_changed(void);
void d3d_clear(FxU32 color, FxU32 alpha, FxU32 depth);
void d3d_swap(int interval);
void d3d_present_front_if_needed(int force);
void d3d_lfb_sync_to_shadow(int buf);                /* GPU -> shadow */
void d3d_lfb_upload(int buf, int x, int y, int w, int h); /* shadow -> GPU */
int  d3d_mirror_mask(int x, int y, int w, int h, const unsigned char *m, int src_x); /* native mirror */
int  d3d_mirror_save(void);
int  d3d_mirror_restore(void);
int  d3d_box_keep(int op);
void d3d_mirror_release(void);
TexEntry *d3d_tex_get(int tmu, FxU32 addr, const GrTexInfo *info);
void d3d_tex_invalidate(int tmu, FxU32 addr, FxU32 size);
int  d3d_palette_row(const FxU32 *pal);
void d3d_release_textures(void);

/* stall watchdog (gl_watch.c, debug build only) */
#if NFS2_DEBUG
extern volatile LONG g_watch_last_call, g_watch_swap_tid;
void watch_start(void);
void watch_stop(void);
#define WATCH_CALL() (g_watch_last_call = (LONG)GetTickCount())
/* frame stats counters (gl_api.c frame_stats): what a frame costs, logged with the frame rate */
extern struct fstat_t { unsigned lfb_lock[2], lfb_unlock_w[2], read_region, write_region, readback, tex_dl, tris, clears;
                        double readback_ms, swap_ms, unlock_ms; } g_fs;
#define FSI(stmt) do { stmt; } while (0)
#else
#define WATCH_CALL() ((void)0)
#define FSI(stmt) ((void)0)
#endif

/* window glue (gl_win.c) */
void win_attach(HWND hwnd);
void win_detach(void);
void win_poll_keys(void);
void win_apply_window(void);   /* Release 9 options menu: Windowed or the window size changed */
int  d3d_setting_applied(int id);   /* Release 9 options menu: lay out or pace again after a display setting changed */

/* texture helpers (gl_api.c) */
void tex_dims(FxI32 lod, FxI32 aspect, int *w, int *h);
FxU32 tex_level_bytes(int w, int h, FxI32 format);
FxU32 tex_mem_required(FxI32 smallLod, FxI32 largeLod, FxI32 aspect, FxI32 format);
int tex_bpp(FxI32 format);

#endif
