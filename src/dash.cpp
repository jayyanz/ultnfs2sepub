// Cockpit dashboard for NFS2SEA.EXE: C++ port of the tested assembly cockpit (milestones 1 to 14).
//
// What it draws, in cockpit view (camera mode 0, single screen), on top of the 3D view and
// under the HUD:
//   the static dash (dashNN "dash" shape, 640x480, tiled into 256x256 textures), the Lotus GT1
//   body panels (car 7), the rev and speed needles and their pivot caps, the Ferrari 355 gear
//   readout (car 2), the Ford Indigo digital readouts (car 4), the rear-view mirror placed in the
//   dash's mirror glass (and the McLaren F1's second, left mirror), and the steering wheel.
// Each piece follows the software version's cockpit.
//
// Floating point: computed in long double and rounded to float where the assembly stored a
// float, so the results are identical to the tested assembly under the game's FPU settings
// (needs -fexcess-precision=standard on x87).
#include "common.h"
#include "game.h"

// ---- constants ----
enum {
    ST_TEXTURE = 0x01, ST_DEPTH = 0x0a,
    TILE_BYTES = 0x20008, MAXTILES = 52, NWHEEL = 11, NGEAR = 8, NDIG = 14, NGLYPH = 13,
    DIG_CAR = 4, HD_CAR = 7, MIR1_CAR = 0, RECOL_CAR = 5, GEAR_CAR = 2,
    MIR_X0 = 486, MIR_Y0 = 40, MIR_W = 150, MIR_H = 70, MAXPAD = 8,
};

struct Vertex {                 // THRASH vertex, 0x20 bytes
    float x, y;
    u32 z;
    u32 oow;                    // 0x3f7fff00
    u32 argb;
    u32 pad;
    float s, t;
};

struct Tile {                   // one textured screen rectangle, 0x38 bytes
    float x0, y0, x1, y1;       // screen rectangle
    float s1, t1;               // texture extent
    u8 rec[0x20];               // texture record from G_MKTEX; handle at +0x14
};

struct Gauge {                  // a needle gauge
    int cx, cy, len, max;       // centre, needle length, index of the last tip
    u32 main, edge;             // ARGB
    int tipx, tipy;             // current tip
    int ang[16];                // tip angles, 1024 per circle
};

static u32 rec_handle(const u8 *rec) { return *(const u32 *)(rec + 0x14); }

// shape header (FSH): type +0, width +4, height +6, position +12/+14 (10 bits), pixels +16
static inline u32 sh_w(const u8 *s) { return *(const unsigned short *)(s + 4); }
static inline u32 sh_h(const u8 *s) { return *(const unsigned short *)(s + 6); }

// ---- state (names as in the assembly) ----
static const u32 st_scale_bits = 0x3b808101;    // 1 / (255 * 0.99998474)
static int  state;                  // 0 none, 1 loaded, 2 ready, 3 failed
static u32  archive;
static u8  *dashshp, *palshp;
static int  ntiles, ndash, ndash_need, nwheel_tiles;
static int  wheel_ok, wheel_tiles_ok, wheel_all, wheel_cnt, wheel_first;   // wheel_first: tile index
static int  last_frame = -1;
static u32  save_size, save_pal;
static int  last_hook = -1, drawn, reason;
static int  mt_sx, mt_sy, mt_tx, mt_ty, mt_w, mt_h, mt_skip;
static u32  mt_ts = 256;
static float mt_sc;
static u8  *wheel_shp[NWHEEL];
static const char wheel_names[NWHEEL][8] = { "04cw", "12cw", "18cw", "27cw", "38cw",
                                             "04cc", "12cc", "18cc", "27cc", "38cc", "00cc" };
static Vertex vtx[4] = { { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 }, { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 },
                         { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 }, { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 } };
static Vertex nvtx[4] = { { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 }, { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 },
                          { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 }, { 0, 0, 0, 0x3f7fff00, 0xffffffff, 0, 0, 0 } };
static int  needles_ok;
static int  ncaps, caps_first;
static u8  *cap_shp[2];
static u32  cartype;
static int  ngear, gear_first, gear_found;
static int  mir_ok;
static u32  paint;
static u32  hd_arch;
static u8  *hd_ext[2], *hd_pal;
static int  nhd, hd_first;
static u8   rgbpal[768];
static int  mir_fresh, mpad, npad, mir_now;
static u8  *mirshp;
static int  mir_x, mir_y, mf_x, mf_y, mf_w, mf_h, glass, gx0, gy0, gx1, gy1;
static int  nmirf, mirf_first, ncover, cover_first, ncover_px;
static u8  *mir1shp;
static int  mir1_ok, nmir1, mir1_first, nlglass;
static int  dig_ok, dig_found, dig_first, white_ok;
static u32  tach_col;
static int  dig_pts[10];
static u8  *dig_shp[NDIG];
static const char dig_names[NDIG][8] = { "dig0", "dig1", "dig2", "dig3", "dig4", "dig5", "dig6", "dig7",
                                         "dig8", "dig9", "digN", "digR", "digC", "tach" };
static const char gear_chars[8] = { 'R', 'N', '1', '2', '3', '4', '5', '6' };
static char strbuf[16];
static u8  *gear_shp[NGEAR];
static const char gear_names[NGEAR][8] = { "r   ", "n   ", "1   ", "2   ", "3   ", "4   ", "5   ", "6   " };
static u8   whiterec[0x20];
static Gauge gaugeA, gaugeB;
static u32  whitepal[256];
static const char str_ext0[8] = "ext0", str_ext1[8] = "ext1", str_hdpal[8] = "0000";
static const char str_mirr[8] = "mirr", str_mir1[8] = "mir1";

static Tile tiles[MAXTILES];
static char pathbuf[260];
static char logbuf[512];
static u8   tilebuf[16 + 256 * 256];
static u8   covershp[16 + 256 * 256];
static u32  hist[256];
static unsigned short sbuf[MIR_W * MIR_H], mbuf[MIR_W * MIR_H], lbuf[MIR_W * MIR_H];
static u8   mmask[MIR_W * MIR_H], lmask[MIR_W * MIR_H];
static unsigned short pbuf[MAXPAD * MIR_H];
static int  m1_x, m1_y, m1_w, m1_h;            // McLaren F1 left mirror frame: screen position and size
static u8   pmask[MAXPAD * MIR_H];

// ---- log: dashlog.txt (the assembly builds' format) in the logs folder in the game folder ----
static void log_write(void)
{
    char path[MAX_PATH];   // g_logdir + "dashlog.txt", built by hand (no further imports for the tests' emulator)
    static const char name[] = "dashlog.txt";
    int i = 0, j = 0;
    while (g_logdir[i] && i < MAX_PATH - (int)sizeof name) { path[i] = g_logdir[i]; i++; }
    do path[i++] = name[j]; while (name[j++]);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, NULL, FILE_END);
    int n = lstrlenA(logbuf);
    logbuf[n] = '\r'; logbuf[n + 1] = '\n';
    DWORD w;
    WriteFile(h, logbuf, (DWORD)(n + 2), &w, NULL);
    CloseHandle(h);
}
#ifdef ULT_LOGGING
// dashlog.txt keeps the assembly builds' format (the comparison tests check it line for line);
// every line also goes into ultnfs2se.log with its time, so one file has the whole session
#define LOG(...) do { game_sprintf(logbuf, __VA_ARGS__); ult_log("dash| %s", logbuf); log_write(); } while (0)
#else
#define LOG(...) do { } while (0)   // normal build: no dashlog.txt
#endif

// ---- small helpers ----
static inline int fist(long double v)          // x87 fistp: current rounding mode
{
    int r;
    __asm__ ("fistpl %0" : "=m"(r) : "t"(v) : "st");
    return r;
}
static inline long double fsqrt(long double v)
{
    long double r;
    __asm__ ("fsqrt" : "=t"(r) : "0"(v));
    return r;
}

// (a * b) >> 16, rounded (as the software version)
static inline int mulfix(int a, int b)
{
    long long p = (long long)a * b;
    u32 lo = (u32)p, hi = (u32)((unsigned long long)p >> 32);
    return (int)((hi << 16) + (lo >> 16) + ((lo >> 15) & 1));
}

// angle (1024 per circle) -> sin * 65536 (the game's sine table)
static inline int sinfix(int a)
{
    u32 low = (u32)a & 0xff;
    u32 idx = (a & 0x100) ? 256 - low : low;
    int v = GAME_I32(G_SINTAB + idx * 4);
    return (a & 0x200) ? -v : v;
}

static inline float f32bits(u32 b) { union { u32 u; float f; } x; x.u = b; return x.f; }

// free texture memory in bytes (0 if none)
static u32 tex_free(void)
{
    u32 top = thrash_texmax(0);
    u32 next = GAME_U32(G_TEXNEXT);
    return top >= next ? top - next : 0;
}

static void wheel_pos(const u8 *s)       // mt_sx / mt_sy = screen position from the shape header
{
    mt_sx = *(const unsigned short *)(s + 12) & 0x3ff;
    mt_sy = *(const unsigned short *)(s + 14) & 0x3ff;
}

static void conv_begin(void)
{
    save_size = GAME_U32(G_TEX_SIZE);
    save_pal = GAME_U32(G_TEX_PAL);
    GAME_U32(G_TEX_SIZE) = 256;
    GAME_U32(G_TEX_PAL) = (u32)(palshp + 16);
}
static void conv_end(void)
{
    GAME_U32(G_TEX_SIZE) = save_size;
    GAME_U32(G_TEX_PAL) = save_pal;
}

// ---- tiling ----
static void tile_dims(const u8 *s)
{
    u32 w = sh_w(s) - (u32)mt_tx, h = sh_h(s) - (u32)mt_ty;
    mt_w = (int)(w <= mt_ts ? w : mt_ts);
    mt_h = (int)(h <= mt_ts ? h : mt_ts);
}

static int tile_scan(const u8 *s)        // 1 if any pixel of the current tile is not 0xff
{
    u32 sw = sh_w(s);
    for (u32 y = 0; y < (u32)mt_h; y++) {
        const u8 *row = s + 16 + (mt_ty + y) * sw + mt_tx;
        for (u32 x = 0; x < (u32)mt_w; x++) if (row[x] != 0xff) return 1;
    }
    return 0;
}

static int count_tiles(const u8 *s)
{
    int n = 0;
    for (mt_ty = 0; ; ) {
        for (mt_tx = 0; ; ) {
            tile_dims(s);
            if (tile_scan(s)) n++;
            mt_tx += mt_ts;
            if (!((u32)mt_tx < sh_w(s))) break;
        }
        mt_ty += mt_ts;
        if (!((u32)mt_ty < sh_h(s))) break;
    }
    return n;
}

// 8-bit shape s at screen (mt_sx, mt_sy) -> mt_ts-sized tiles appended to tiles[]
static void make_tiles(const u8 *s)
{
    mt_sc = (float)((long double)f32bits(st_scale_bits) * 256.0f / (long double)(int)mt_ts);
    u32 sw = sh_w(s);
    for (mt_ty = 0; ; ) {
        for (mt_tx = 0; ; ) {
            tile_dims(s);
            if ((!mt_skip || tile_scan(s)) && ntiles < MAXTILES) {
                *(u32 *)(tilebuf + 0) = 0x7b;
                *(unsigned short *)(tilebuf + 4) = (unsigned short)mt_ts;
                *(unsigned short *)(tilebuf + 6) = (unsigned short)mt_ts;
                *(u32 *)(tilebuf + 8) = 0;
                *(u32 *)(tilebuf + 12) = 0;
                for (u32 y = 0; y < mt_ts; y++) {
                    u8 *dst = tilebuf + 16 + y * mt_ts;
                    const u8 *src = s + 16 + (mt_ty + y) * sw + mt_tx;
                    for (u32 x = 0; x < mt_ts; x++)
                        dst[x] = (y < (u32)mt_h && x < (u32)mt_w) ? src[x] : 0xff;
                }
                GAME_U32(G_TEX_SIZE) = mt_ts;           // converter: TxT, no resampling
                Tile *t = &tiles[ntiles];
                game_mktex(tilebuf, t->rec);
                int x = mt_sx + mt_tx, y = mt_sy + mt_ty;
                t->x0 = (float)x;
                t->x1 = (float)((long double)x + mt_w);
                t->y0 = (float)y;
                t->y1 = (float)((long double)y + mt_h);
                t->s1 = (float)((long double)mt_w * mt_sc);
                t->t1 = (float)((long double)mt_h * mt_sc);
                ntiles++;
            }
            mt_tx += mt_ts;
            if (!((u32)mt_tx < sw)) break;
        }
        mt_ty += mt_ts;
        if (!((u32)mt_ty < sh_h(s))) break;
    }
}

// one tile of size T (smallest power of two >= max(w, h), 16..256) at the shape's position
static void small_tile(const u8 *s)
{
    if (!s || s[0] != 0x7b) return;
    u32 m = sh_w(s) >= sh_h(s) ? sh_w(s) : sh_h(s);
    u32 t = 16;
    while (t < m) t <<= 1;
    if (t > 256) return;
    mt_ts = t;
    wheel_pos(s);
    mt_skip = 0;
    make_tiles(s);
}

static void draw_tiles(const Tile *t, int n)
{
    for (; n > 0; n--, t++) {
        u32 h = rec_handle(t->rec);
        if (h != GAME_U32(G_CUR_TEX)) {
            GAME_U32(G_CUR_TEX) = h;
            thrash_setstate(ST_TEXTURE, h);
        }
        vtx[0].x = vtx[3].x = t->x0;
        vtx[1].x = vtx[2].x = t->x1;
        vtx[0].y = vtx[1].y = t->y0;
        vtx[2].y = vtx[3].y = t->y1;
        vtx[1].s = vtx[2].s = t->s1;
        vtx[2].t = vtx[3].t = t->t1;
        thrash_drawquad(&vtx[0], &vtx[1], &vtx[2], &vtx[3]);
    }
}

// steering angle -> wheel frame index 2..12 (thresholds as the software version)
static int wheel_frame(int a)
{
    int f = 2;
    if (a < 0) { a = -a; if (!GAME_U32(G_MIRRORED)) f = 7; }
    else if (GAME_U32(G_MIRRORED)) f = 7;
    if (a < 3) return 12;
    if (a < 10) return f;
    if (a < 40) return f + 1;
    if (a < 60) return f + 2;
    if (a < 90) return f + 3;
    return f + 4;
}

// ---- white texture, needles ----
static void make_white(void)
{
    if (white_ok) return;
    if (tex_free() < 0x1000) return;
    u32 size = GAME_U32(G_TEX_SIZE), pal = GAME_U32(G_TEX_PAL);
    for (int i = 0; i < 256; i++) whitepal[i] = 0xffffffffu;   // all white (as the assembly's data)
    GAME_U32(G_TEX_SIZE) = 16;
    GAME_U32(G_TEX_PAL) = (u32)whitepal;
    *(u32 *)(tilebuf + 0) = 0x7b;
    *(u32 *)(tilebuf + 4) = 16 | (16 << 16);
    *(u32 *)(tilebuf + 8) = 0;
    *(u32 *)(tilebuf + 12) = 0;
    ult_memset(tilebuf + 16, 0, 256);
    game_mktex(tilebuf, whiterec);
    GAME_U32(G_TEX_PAL) = pal;
    GAME_U32(G_TEX_SIZE) = size;
    white_ok = 1;
}

static int isqrt(int v)                   // floor(sqrt(v)), as the assembly computed it
{
    u32 c = (u32)fist(fsqrt((long double)v));
    while ((u32)(c * c) > (u32)v) c--;
    while ((u32)((c + 1) * (c + 1)) <= (u32)v) c++;
    return (int)c;
}

static void gauge_init(const int *p, Gauge *g, int n)
{
    g->cx = p[0]; g->cy = p[1];
    g->max = n - 1;
    int dx = p[2] - g->cx, dy = p[3] - g->cy;
    g->len = isqrt((int)((u32)dx * (u32)dx + (u32)dy * (u32)dy));
    for (int i = 0; i < n; i++)
        g->ang[i] = game_atan2(-(p[2 + 2 * i + 1] - g->cy), p[2 + 2 * i] - g->cx);
    const u8 *c = (const u8 *)(G_NEEDLECOL + cartype * 6);
    g->main = 0xff000000u | (u32)c[0] << 16 | (u32)c[1] << 8 | c[2];
    g->edge = 0xff000000u | (u32)c[3] << 16 | (u32)c[4] << 8 | c[5];
}

static int gauge_angle(const Gauge *g, int v)
{
    if (v < 0) v = 0;
    int i = v >> 16;
    if (!(i < g->max)) return g->ang[g->max];
    int d = (int)(((u32)(g->ang[i] - g->ang[i + 1]) & 0xff) * ((u32)v & 0xffff)) >> 16;
    return g->ang[i] - d;
}

static void gauge_tip(Gauge *g, int a)
{
    g->tipy = g->cy - mulfix(sinfix(a), g->len);
    g->tipx = mulfix(sinfix(a + 0x100), g->len) + g->cx;
}

static void needle_one(const Gauge *g, float ux, float uy, float hw, float ext, u32 col)
{
    float ax = (float)((long double)g->cx - (long double)ux * ext);
    float ay = (float)((long double)g->cy - (long double)uy * ext);
    float bx = (float)((long double)g->tipx + (long double)ux * ext);
    float by = (float)((long double)g->tipy + (long double)uy * ext);
    float ox = (float)(-((long double)uy * hw));
    float oy = (float)((long double)ux * hw);
    nvtx[0].x = (float)((long double)ax + ox); nvtx[0].y = (float)((long double)ay + oy);
    nvtx[1].x = (float)((long double)bx + ox); nvtx[1].y = (float)((long double)by + oy);
    nvtx[2].x = (float)((long double)bx - ox); nvtx[2].y = (float)((long double)by - oy);
    nvtx[3].x = (float)((long double)ax - ox); nvtx[3].y = (float)((long double)ay - oy);
    nvtx[0].argb = nvtx[1].argb = nvtx[2].argb = nvtx[3].argb = col;
    thrash_drawquad(&nvtx[0], &nvtx[1], &nvtx[2], &nvtx[3]);
}

// edge quad (half width 1.5, ends extended by 1), then the core (half width 0.5)
static void needle_quads(const Gauge *g)
{
    long double dx = (long double)g->tipx - g->cx, dy = (long double)g->tipy - g->cy;
    float fdx = (float)dx, fdy = (float)dy;
    long double len = fsqrt(dx * dx + dy * dy);
    float flen = (float)len;
    if (len == 0) return;                                   // zero-length needle
    float ux = (float)((long double)fdx / flen);
    float uy = (float)((long double)fdy / flen);
    needle_one(g, ux, uy, 1.5f, 1.0f, g->edge);
    needle_one(g, ux, uy, 0.5f, 0.0f, g->main);
}

static void draw_needles(u8 *car)
{
    gauge_tip(&gaugeA, gauge_angle(&gaugeA, (int)(*(u32 *)(car + CAR_REV) * 65u)));
    gauge_tip(&gaugeB, gauge_angle(&gaugeB, mulfix(*(int *)(car + CAR_SPEED), 0x1eb8)));
    u32 h = rec_handle(whiterec);
    if (h != GAME_U32(G_CUR_TEX)) { GAME_U32(G_CUR_TEX) = h; thrash_setstate(ST_TEXTURE, h); }
    needle_quads(&gaugeA);
    needle_quads(&gaugeB);
}

static void needles_setup(void)
{
    needles_ok = 0;
    if (cartype == 4) return;                   // digital dash: no needles (as the software version)
    u8 *a = dashshp;
    u32 next = *(u32 *)a >> 8;
    if (next) {
        a += next;
        if (a[0] == 0x7c && *(u32 *)(a + 4) >= 29) {
            const int *p = (const int *)(a + 8);
            gauge_init(p, &gaugeA, 11);
            gauge_init(p + 24, &gaugeB, 16);
            make_white();
            if (white_ok) {
                needles_ok = 1;
                LOG("  needles: rev centre (%d,%d) len %d, speed centre (%d,%d) len %d",
                    gaugeA.cx, gaugeA.cy, gaugeA.len, gaugeB.cx, gaugeB.cy, gaugeB.len);
                return;
            }
        }
    }
    LOG("  needles: none for this car");
}

// ---- pivot caps, gear readout (car 2), digital dash (car 4) ----
static void caps_setup(void)
{
    ncaps = 0;
    if (cartype == 3 || cartype == 4) return;
    if (tex_free() < 0x10000) return;
    caps_first = ntiles;
    for (int i = 0; i < 2; i++) small_tile(cap_shp[i]);
    ncaps = ntiles - caps_first;
    LOG("  pivot caps: %d", ncaps);
}

static void gear_setup(void)
{
    ngear = 0;
    if (gear_found != NGEAR) return;
    if (tex_free() < 0x10000) return;
    gear_first = ntiles;
    int i;
    for (i = 0; i < NGEAR; i++) {
        small_tile(gear_shp[i]);
        if (ntiles - gear_first != i + 1) break;
    }
    if (i == NGEAR) ngear = NGEAR;
    LOG("  gear readout: tiles=%d enabled=%d", ntiles - gear_first, ngear);
}

static void digital_setup(void)
{
    dig_ok = 0;
    if (dig_found != NDIG) return;
    u8 *a = dashshp;
    u32 next = *(u32 *)a >> 8;
    if (!next) return;
    a += next;
    if (a[0] != 0x7c || *(u32 *)(a + 4) < 5) return;
    ult_memcpy(dig_pts, a + 8, sizeof dig_pts);
    const u8 *tach = dig_shp[13];
    if (tach[0] != 0x7b) return;
    tach_col = *(u32 *)(palshp + 16 + tach[16] * 4) | 0xff000000u;
    make_white();
    if (!white_ok) return;
    if (tex_free() < 0x10000) return;
    dig_first = ntiles;
    int i;
    for (i = 0; i < NGLYPH; i++) {
        small_tile(dig_shp[i]);
        if (ntiles - dig_first != i + 1) break;
    }
    if (i == NGLYPH) dig_ok = 1;
    LOG("  digital dash: glyph tiles=%d enabled=%d tach (%d,%d)-(%d,%d)", ntiles - dig_first, dig_ok,
        dig_pts[0], dig_pts[1], dig_pts[2], dig_pts[3]);
}

static void itoa_s(int v, char *buf)
{
    char *p = buf;
    u32 u = (u32)v;
    if (v < 0) { *p++ = '-'; u = 0u - u; }
    char *s = p;
    do { *p++ = (char)('0' + u % 10); u /= 10; } while (u);
    *p = 0;
    for (char *e = p - 1; s < e; s++, e--) { char c = *s; *s = *e; *e = c; }
}

// right-aligned at edx, top ebx; chars without a glyph use bit1's width
static void draw_string(int right, int top)
{
    int n = lstrlenA(strbuf);
    while (n > 0) {
        u8 c = (u8)strbuf[--n];
        int g;
        if (c == 'N') g = 10;
        else if (c == 'R') g = 11;
        else if (c == 0xb0) g = 12;
        else if ((u32)(c - '0') < 10) g = c - '0';
        else {
            if (cap_shp[0]) right -= (int)sh_w(cap_shp[0]);
            continue;
        }
        right -= (int)sh_w(dig_shp[g]);
        Tile t = tiles[dig_first + g];
        long double w = (long double)t.x1 - t.x0, h = (long double)t.y1 - t.y0;
        t.x0 = (float)right;
        t.x1 = (float)(w + right);
        t.y0 = (float)top;
        t.y1 = (float)(h + top);
        draw_tiles(&t, 1);
    }
}

static void draw_digital(u8 *car)
{
    u32 g = car[CAR_GEAR];
    if (g < 8) { strbuf[0] = gear_chars[g]; strbuf[1] = 0; draw_string(dig_pts[8], dig_pts[9]); }
    // speed: fixed multiply as the software version, then / 65536 rounded towards zero
    int sp = mulfix((int)GAME_U32(G_SPEEDFAC), *(int *)(car + CAR_SPEED));
    if (sp < 0) sp += 0xffff;
    sp >>= 16;
    itoa_s(sp, strbuf);
    draw_string(dig_pts[6], dig_pts[7]);
    *(u32 *)strbuf = 0x00b03236;                // "62" and the degree sign
    draw_string(dig_pts[4], dig_pts[5]);
    // tach bar
    u8 *spec = *(u8 **)(car + CAR_SPEC);
    if (!spec) return;
    int maxrev = *(int *)(spec + SPEC_MAXREV);
    if (!maxrev) return;
    int range = dig_pts[2] - dig_pts[0];
    int q = (int)((u32)*(int *)(car + CAR_REV) * (u32)range) / maxrev;
    if (q > range) q = range;
    if (q <= 0) return;
    int x1 = q + dig_pts[0];
    u32 h = rec_handle(whiterec);
    if (h != GAME_U32(G_CUR_TEX)) { GAME_U32(G_CUR_TEX) = h; thrash_setstate(ST_TEXTURE, h); }
    nvtx[0].x = nvtx[3].x = (float)dig_pts[0];
    nvtx[1].x = nvtx[2].x = (float)x1;
    nvtx[0].y = nvtx[1].y = (float)dig_pts[1];
    nvtx[2].y = nvtx[3].y = (float)dig_pts[3];
    nvtx[0].argb = nvtx[1].argb = nvtx[2].argb = nvtx[3].argb = tach_col;
    thrash_drawquad(&nvtx[0], &nvtx[1], &nvtx[2], &nvtx[3]);
}

// ---- paint recolour: palette shape -> RGB -> paint -> back ----
static void recolour(u8 *pal)
{
    if (pal[0] != 0x2a) return;
    u8 *e = pal + 16;
    for (int i = 0; i < 256; i++) {
        rgbpal[i * 3 + 2] = e[i * 4 + 0];
        rgbpal[i * 3 + 1] = e[i * 4 + 1];
        rgbpal[i * 3 + 0] = e[i * 4 + 2];
    }
    paint = GAME_U32(G_PAINT + GAME_U32(G_SLOT) * 64);
    game_recolour(cartype, paint, rgbpal, 256);
    for (int i = 0; i < 256; i++) {
        e[i * 4 + 0] = rgbpal[i * 3 + 2];
        e[i * 4 + 1] = rgbpal[i * 3 + 1];
        e[i * 4 + 2] = rgbpal[i * 3 + 0];
    }
    LOG("  dash recoloured to paint %d", paint);
}

// Lotus GT1 body panels: HD palette to the paint, ext0 / ext1 tiled with it
static void hd_tiles(void)
{
    nhd = 0;
    if (!hd_pal || !hd_ext[0] || !hd_ext[1]) return;
    if (tex_free() < 0x40000) return;
    recolour(hd_pal);
    u32 pal = GAME_U32(G_TEX_PAL);
    GAME_U32(G_TEX_PAL) = (u32)(hd_pal + 16);
    hd_first = ntiles;
    small_tile(hd_ext[0]);
    small_tile(hd_ext[1]);
    GAME_U32(G_TEX_PAL) = pal;
    int n = ntiles - hd_first;
    if (n == 2) nhd = n;
    LOG("  body panels ext0/ext1: tiles=%d", n);
}

// ---- rear-view mirror (milestones 7, 10, 14) ----
// The game renders its mirror view (150x70) into the back buffer before the HUD. In cockpit
// view mirror_pos moves it onto the dash's mirror glass and saves the pixels it covers; at HUD
// time mirror_restore keeps the mirror on the glass pixels only and puts the forward view back
// elsewhere, then the mirror frame tile (glass punched out) is drawn over it.
static int mpl_dy;              // two placements: the cropped view's mirror this many rows below the art's
static int mpl_crop_off;        // no cockpit mirror in the cropped view (the 3dfx mirror box there)
static int mpl_view43;          // the 4:3 placement in use (4:3 cockpit view, or a 4:3 picture)
static void place_sync(void);
static int mirror_active(void)
{
    if (!(mir_ok && state == 2 && GAME_U32(G_SPLIT) != 1 && GAME_U8(G_CAMMODE0) == 0)) return 0;
    if (mpl_dy || mpl_crop_off) {
        place_sync();
        if (mpl_crop_off && !mpl_view43) return 0;
    }
    return 1;
}

// glass columns left of the view (glass wider than MIR_W: DSH01), filled from the view's edge
static void mirror_pad_prep(const u8 *s, int w, int h)
{
    mpad = 0; npad = 0;
    ult_memset(pmask, 0, sizeof pmask);
    int p = mir_x - gx0 - mf_x;
    if (p > 0) {
        if (p > MAXPAD) p = MAXPAD;
        if (p > mir_x) p = mir_x;
        if (p > 0) {
            mpad = p;
            for (int r = 0; r < MIR_H; r++)
                for (int c = 0; c < mpad; c++) {
                    int x = mir_x - mpad + c - mf_x, y = mir_y + r - mf_y;
                    if (x < 0 || x >= w || y < 0 || y >= h) continue;
                    if (s[16 + y * w + x] != (u32)glass) continue;
                    pmask[r * MAXPAD + c] = 1;
                    npad++;
                }
        }
    }
    LOG("  mirror: glass left of the view, %d columns, %d pixels filled from the view edge", mpad, npad);
}

static void mirror_pad_fill(void)
{
    if (!mpad || !npad) return;
    int x = mir_x - mpad;
    thrash_lfbread(x, mir_y, mpad, MIR_H, pbuf);
    for (int r = 0; r < MIR_H; r++) {
        unsigned short v = mbuf[r * MIR_W];
        for (int c = 0; c < mpad; c++) if (pmask[r * MAXPAD + c]) pbuf[r * mpad + c] = v;
    }
    thrash_lfbwrite(x, mir_y, mpad, MIR_H, pbuf);
}

// Widescreen: with the cockpit dropped down, the top of the art (and the mirror with it) can be off the
// screen or under the HUD's top bar. Per car and screen shape (jayyanz's choices, 26 Nov 2026, from the
// mirror position review in Wine at 16:10, 16:9 and 21:9): 'a' the mirror where the art has it, 'l' the
// mirror frame (and the McLaren F1's left mirror) lowered to the first art row clear of the bar, 'b' no
// cockpit mirror, the game's own 3dfx mirror box instead (the Mustang at 21:9: its mirror is part of the
// A-frame and wholly hidden). Screens wider than 21:9 use the 21:9 column. The Ford GT90 is lowered by its
// frame, not its mounting arms, so the arms run up under the bar as in its 16:10 picture.
// nfs2glide.dll gives the clear row (0 with MirrorBelowHud=0 or not wide); no nfs2glide.dll: nothing moves.
// The shapes are loaded fresh each race.
static const char mir_place[12][4] = {
    "lll", "lll", "lll", "all", "aaa", "aab", "lll", "aal", "lll", "lll", "all", "all"
};
enum { GT90_CAR = 3 };
typedef int (__cdecl *clear_y_fn)(void);
typedef int (__cdecl *wide_k_fn2)(void);

static void shape_lower(u8 *s, int dy)
{
    unsigned short *y = (unsigned short *)(s + 14);
    *y = (unsigned short)((*y & ~0x3ff) | ((*y & 0x3ff) + dy));
}

// Release 9: on a wide screen the camera cycle has both cockpit views, so a lowered mirror ('l') needs two
// placements in one race: [0] lowered, for the cropped view; [1] where the art has it, for the 4:3 view (and
// whenever the picture is 4:3). Both are built at race load (mirror_prep2) and the one in use follows the
// view (place_sync). 'b' cars keep the art's mirror for the 4:3 view and the 3dfx box in the cropped view.
typedef int (__cdecl *ck43_fn)(int);
typedef int (__cdecl *box_keep_fn)(int);
static box_keep_fn g_boxkeep;          // nfs2glide.dll: the game's 3dfx mirror box kept in front of the dash
static ck43_fn g_f43;
static wide_k_fn2 g_fk;

static void mirror_drop(void)
{
    mpl_dy = 0; mpl_crop_off = 0;
    if (!mirshp || mirshp[0] != 0x7b || cartype >= 12) return;
    HMODULE h = GetModuleHandleA("nfs2glide.dll");
    clear_y_fn f = h ? (clear_y_fn)GetProcAddress(h, "nfs2glide_cockpit_clear_y") : 0;
    wide_k_fn2 fk = h ? (wide_k_fn2)GetProcAddress(h, "nfs2glide_wide_k") : 0;
    g_f43 = h ? (ck43_fn)GetProcAddress(h, "nfs2glide_cockpit_43") : 0;
    g_fk = fk;
    if (!f || !fk) return;
    int cy = f(), k = fk();
    if (cy <= 0 || k <= 0 || k >= 65536) return;
    // screen shape from k = (4/3) / aspect: aspect x 1000 = 4/3 x 65536 x 1000 / k
    int asp = (int)((4LL * 65536 * 1000) / (3LL * k));
    int band = asp < 1690 ? 0 : asp < 2060 ? 1 : 2;
    char how = mir_place[cartype][band];
    if (how == 'b') {
        mpl_crop_off = g_f43 != 0;
        if (!mpl_crop_off) { mirshp = 0; mir1shp = 0; }
        LOG("  mirror: aspect %d/1000, the 3dfx mirror box in the cropped cockpit view%s", asp,
            mpl_crop_off ? ", the cockpit mirror where the art has it in the 4:3 view" : "");
        return;
    }
    if (how != 'l') { LOG("  mirror: aspect %d/1000, where the art has it", asp); return; }
    int clear = (cy + 0xffff) >> 16;
    int top = *(const unsigned short *)(mirshp + 14) & 0x3ff;
    int anchor = top;
    if (cartype == GT90_CAR) {                  // first row of the frame itself, below the mounting arms
        int w = (int)sh_w(mirshp), hh = (int)sh_h(mirshp);
        for (int r = 0; r < hh; r++) {
            int n = 0;
            for (int x = 0; x < w; x++) n += mirshp[16 + r * w + x] != 0xff;
            if (n > w / 3) { anchor = top + r; break; }
        }
    }
    int dy = clear - anchor;
    if (dy <= 0) { LOG("  mirror: aspect %d/1000, already clear of the top bar", asp); return; }
    if (g_f43) {
        mpl_dy = dy;
        LOG("  mirror: aspect %d/1000, cropped view lowered %d rows below the top bar (art top %d -> %d), 4:3 view where the art has it",
            asp, dy, top, top + dy);
        return;
    }
    shape_lower(mirshp, dy);
    if (mir1shp && mir1shp[0] == 0x7b) shape_lower(mir1shp, dy);
    LOG("  mirror: aspect %d/1000, lowered %d rows below the top bar (art top %d -> %d)", asp, dy, top, top + dy);
}

static void mirror_prep(void)
{
    mir_ok = 0;
    u8 *s = mirshp;
    if (s && s[0] == 0x7b) {
        int w = (int)sh_w(s), h = (int)sh_h(s);
        if (w >= 2 && h >= 2 && w <= 256 && h <= 256) {
            mf_w = w; mf_h = h;
            wheel_pos(s);
            mf_x = mt_sx; mf_y = mt_sy;
            ult_memset(hist, 0, sizeof hist);
            for (int i = 0; i < w * h; i++) hist[s[16 + i]]++;
            int best = 0;
            for (int i = 0; i < 255; i++) if (hist[i] > hist[best]) best = i;      // 255 = transparent
            if (hist[best]) {
                glass = best;
                gx0 = 99999; gy0 = 99999; gx1 = -1; gy1 = -1;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                        if (s[16 + y * w + x] == (u32)glass) {
                            if (x < gx0) gx0 = x;
                            if (x > gx1) gx1 = x;
                            if (y < gy0) gy0 = y;
                            if (y > gy1) gy1 = y;
                        }
                // view rect: right edge on the glass's right edge, centred vertically, on screen
                int vx = gx1 + mf_x + 1 - MIR_W;
                if (vx < 0) vx = 0;
                if (vx > 640 - MIR_W) vx = 640 - MIR_W;
                mir_x = vx;
                int vy = ((gy0 + gy1 + 1) >> 1) + mf_y - MIR_H / 2;
                if (vy < 0) vy = 0;
                if (vy > 480 - MIR_H) vy = 480 - MIR_H;
                mir_y = vy;
                mirror_pad_prep(s, w, h);
                // glass mask over the view rect
                for (int r = 0; r < MIR_H; r++)
                    for (int c = 0; c < MIR_W; c++) {
                        int i = r * MIR_W + c;
                        mmask[i] = 0;
                        int x = mir_x + c - mf_x, y = mir_y + r - mf_y;
                        if (x < 0 || x >= w || y < 0 || y >= h) continue;
                        if (s[16 + y * w + x] == (u32)glass) mmask[i] = 1;
                    }
                // cover shape (dash pixels under the glass); glass punched out of the frame and the dash
                *(u32 *)(covershp + 0) = 0x7b;
                *(unsigned short *)(covershp + 4) = (unsigned short)w;
                *(unsigned short *)(covershp + 6) = (unsigned short)h;
                *(u32 *)(covershp + 8) = *(u32 *)(s + 8);
                *(u32 *)(covershp + 12) = *(u32 *)(s + 12);
                ncover_px = 0;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        int i = y * w + x;
                        covershp[16 + i] = 0xff;
                        if (s[16 + i] != (u32)glass) continue;
                        s[16 + i] = 0xff;                                   // frame: glass transparent
                        u32 sy = (u32)(mf_y + y), sx = (u32)(mf_x + x);
                        if (sy >= 480 || sx >= 640) continue;
                        u8 *d = dashshp + 16 + sy * 640 + sx;
                        if (*d == 0xff) continue;
                        covershp[16 + i] = *d;
                        *d = 0xff;                                          // dash: glass transparent
                        ncover_px++;
                    }
                mir_ok = 1;
                LOG("  mirror: glass index %d, glass top-left (%d,%d), view at (%d,%d), dash pixels under glass %d",
                    glass, gx0 + mf_x, gy0 + mf_y, mir_x, mir_y, ncover_px);
            }
        }
    }
    if (!mir_ok) LOG("  mirror: none (3dfx mirror box kept)");
}

// McLaren F1 left mirror: the left part of the same view, in the mir1 glass at the left edge
static void mir1_prep(void)
{
    mir1_ok = 0;
    if (!mir_ok) return;
    u8 *s = mir1shp;
    if (!s || s[0] != 0x7b) return;
    int w = (int)sh_w(s), h = (int)sh_h(s);
    if (w > 256 || h > 256) return;
    wheel_pos(s);
    m1_x = mt_sx; m1_y = mt_sy; m1_w = w; m1_h = h;
    nlglass = 0;
    for (int r = 0; r < MIR_H; r++)
        for (int c = 0; c < MIR_W; c++) {
            int i = r * MIR_W + c;
            lmask[i] = 0;
            int x = c - mt_sx, y = mir_y + r - mt_sy;
            if (x < 0 || x >= w || y < 0 || y >= h) continue;
            if (s[16 + y * w + x] != (u32)glass) continue;
            lmask[i] = 1;
            nlglass++;
        }
    u8 *p = s + 16;
    for (u32 n = (u32)w * (u32)h; n; n--, p++) if (*p == (u8)glass) *p = 0xff;
    mir1_ok = 1;
    LOG("  left mirror mir1 at (%d,%d): glass pixels %d", mt_sx, mt_sy, nlglass);
}

// ---- native-resolution mirror: nfs2glide.dll does the save and restore on the GPU ----
// The LFB copies above work in 640x480 pixels; scaled up they don't line up with the art's edges. When
// nfs2glide.dll is there, it gets a mask of the mirror area once per build and does both steps at the
// render size. The mask is the glass grown by one art pixel into pixels the dash or a frame covers, so
// the filtered edge of the frame shows mirror behind it, not the forward view. Values: 0 forward view,
// 2 mirror, 3 glass left of the view (the view's left column), 4 McLaren F1 left mirror. Without
// nfs2glide.dll (the 3dfx card on Windows 98) nothing changes.
typedef int (__cdecl *mir_mask_fn)(int, int, int, int, const u8 *, int);
typedef int (__cdecl *mir_step_fn)(void);
static mir_mask_fn g_mmask;
static mir_step_fn g_msave, g_mrest;
static int g_mfound;                // 0 not looked yet, 1 found, -1 not there
static int mir_gpu;                 // the mask was taken: save and restore on the GPU
static int mir_gpu_now;             // saved on the GPU this frame
static u8  gmask[640 * MIR_H];

static int shp_px(const u8 *s, int x0, int y0, int sx, int sy)      // shape pixel at screen sx, sy (0xff off it)
{
    if (!s) return 0xff;
    int w = (int)sh_w(s), h = (int)sh_h(s), x = sx - x0, y = sy - y0;
    if (x < 0 || y < 0 || x >= w || y >= h) return 0xff;
    return s[16 + y * w + x];
}

static u8  *con_now;                // two placements: the cover over the other placement's glass, in use
static int  con_x, con_y;
static int covered(int sx, int sy)                                  // drawn over by the dash or a mirror frame
{
    if (sx < 0 || sy < 0 || sx >= 640 || sy >= 480) return 0;
    if (dashshp[16 + sy * 640 + sx] != 0xff) return 1;
    if (con_now && shp_px(con_now, con_x, con_y, sx, sy) != 0xff) return 1;
    if (shp_px(mirshp, mf_x, mf_y, sx, sy) != 0xff) return 1;
    return mir1_ok && shp_px(mir1shp, m1_x, m1_y, sx, sy) != 0xff;
}

static void mirror_gpu_prep(void)
{
    mir_gpu = 0;
    if (!mir_ok) return;
    if (!g_mfound) {
        HMODULE h = GetModuleHandleA("nfs2glide.dll");
        if (h) {
            g_mmask = (mir_mask_fn)GetProcAddress(h, "nfs2glide_mirror_mask");
            g_msave = (mir_step_fn)GetProcAddress(h, "nfs2glide_mirror_save");
            g_mrest = (mir_step_fn)GetProcAddress(h, "nfs2glide_mirror_restore");
        }
        g_mfound = g_mmask && g_msave && g_mrest ? 1 : -1;
    }
    if (g_mfound < 0) return;           // LFB copies as before (no log line: the equivalence tests compare them)
    int x0 = mir1_ok ? 0 : mir_x - mpad, w = mir_x + MIR_W - x0;
    ult_memset(gmask, 0, sizeof gmask);
    for (int r = 0; r < MIR_H; r++)
        for (int x = x0; x < x0 + w; x++) {
            int c = x - mir_x, v = 0;
            if (c >= 0) v = mmask[r * MIR_W + c] ? 2 : 0;
            else if (c >= -mpad) v = pmask[r * MAXPAD + c + mpad] ? 3 : 0;
            else if (mir1_ok && x < MIR_W) v = lmask[r * MIR_W + x] ? 4 : 0;
            gmask[r * w + x - x0] = (u8)v;
        }
    // grow each region's glass by one pixel into covered pixels of the same region
    int grown = 0;
    for (int r = 0; r < MIR_H; r++)
        for (int x = x0; x < x0 + w; x++) {
            if (gmask[r * w + x - x0] || !covered(x, mir_y + r)) continue;
            int c = x - mir_x, reg = c >= 0 ? 2 : c >= -mpad ? 3 : (mir1_ok && x < MIR_W) ? 4 : 0;
            if (!reg) continue;
            int hit = 0;
            for (int dy = -1; dy <= 1 && !hit; dy++)
                for (int dx = -1; dx <= 1 && !hit; dx++) {
                    int rr = r + dy, xx = x + dx;
                    if (rr < 0 || rr >= MIR_H || xx < x0 || xx >= x0 + w) continue;
                    if (gmask[rr * w + xx - x0] == reg) hit = 1;
                }
            if (hit) { gmask[r * w + x - x0] = (u8)(reg | 0x80); grown++; }
        }
    for (int i = 0; i < w * MIR_H; i++) gmask[i] &= 0x7f;
    mir_gpu = g_mmask(x0, mir_y, w, MIR_H, gmask, mir_x);
    LOG("  mirror: native resolution %s (mask %dx%d at (%d,%d), %d pixels grown under the frame)",
        mir_gpu ? "on" : "refused, LFB copies", w, MIR_H, x0, mir_y, grown);
}

static void mirror_tiles(void)
{
    if (!mir_ok) return;
    if (tex_free() >= 0x40000) {
        mirf_first = ntiles;
        small_tile(mirshp);
        nmirf = ntiles - mirf_first;
        if (ncover_px) {
            cover_first = ntiles;
            small_tile(covershp);
            ncover = ntiles - cover_first;
        }
        LOG("  mirror: frame tiles=%d cover tiles=%d", nmirf, ncover);
        if (nmirf == 1) return;
    }
    mir_ok = 0;                                 // no frame: leave the 3dfx box alone
    LOG("  mirror: none (3dfx mirror box kept)");
}

static void mir1_tiles(void)
{
    if (!mir1_ok) return;
    if (mir_ok && tex_free() >= 0x40000) {
        mir1_first = ntiles;
        small_tile(mir1shp);
        nmir1 = ntiles - mir1_first;
        if (nmir1 == 1) return;
    }
    mir1_ok = 0;
    nmir1 = 0;
}

// ---- two placements (Release 9): both cockpit views in one race ----
struct MirPlace {
    int ok, mir_x, mir_y, mf_x, mf_y, mpad, npad, m1_x, m1_y, nlglass, mir1_ok;
    int mirf_first, nmirf, mir1_first, nmir1, con_first, ncon, con_px, g_x0, g_w, g_grown;
    u8  pmask[MAXPAD * MIR_H], mmask[MIR_W * MIR_H], lmask[MIR_W * MIR_H], gmask[640 * MIR_H];
};
static MirPlace mpl[2];                 // [0] cropped view (lowered), [1] 4:3 view (the art's)
static int mpl_cur = -1;                // placement now in the globals
static int ncon, con_first;             // cover tiles over the other placement's glass, in use
static u8  con_shp[2][16 + 256 * 256];  // dash pixels under the other placement's glass, not under this one's
static int mpl_ax, mpl_ay;              // the frame's art position (cover shapes' top-left)

static void place_store(int p)
{
    MirPlace *m = &mpl[p];
    m->mir_x = mir_x; m->mir_y = mir_y; m->mf_x = mf_x; m->mf_y = mf_y; m->mpad = mpad; m->npad = npad;
    m->m1_x = m1_x; m->m1_y = m1_y; m->nlglass = nlglass; m->mir1_ok = mir1_ok;
    m->mirf_first = mirf_first; m->nmirf = nmirf; m->mir1_first = mir1_first; m->nmir1 = nmir1;
    m->con_first = con_first; m->ncon = ncon;
    ult_memcpy(m->pmask, pmask, sizeof pmask);
    ult_memcpy(m->mmask, mmask, sizeof mmask);
    ult_memcpy(m->lmask, lmask, sizeof lmask);
}

static void place_load(int p)
{
    const MirPlace *m = &mpl[p];
    mir_x = m->mir_x; mir_y = m->mir_y; mf_x = m->mf_x; mf_y = m->mf_y; mpad = m->mpad; npad = m->npad;
    m1_x = m->m1_x; m1_y = m->m1_y; nlglass = m->nlglass; mir1_ok = m->mir1_ok;
    mirf_first = m->mirf_first; nmirf = m->nmirf; mir1_first = m->mir1_first; nmir1 = m->nmir1;
    con_first = m->con_first; ncon = m->ncon;
    ult_memcpy(pmask, m->pmask, sizeof pmask);
    ult_memcpy(mmask, m->mmask, sizeof mmask);
    ult_memcpy(lmask, m->lmask, sizeof lmask);
    con_now = con_shp[p]; con_x = mpl_ax; con_y = mpl_ay;
}

// which placement the picture wants now: the art's in the 4:3 cockpit view and on a 4:3 picture
static int place_want(void)
{
    if (!g_fk) return 0;
    int k = g_fk();
    if (k <= 0 || k >= 0x10000) return 1;
    return g_f43 && g_f43(-1) ? 1 : 0;
}

static void place_use(int p)
{
    place_load(p);
    mpl_cur = p;
    mir_gpu_now = 0;
    if (mir_gpu || g_mfound > 0) {
        const MirPlace *m = &mpl[p];
        mir_gpu = g_mfound > 0 && g_mmask(m->g_x0, mir_y, m->g_w, MIR_H, m->gmask, mir_x);
    }
    LOG("mirror: %s cockpit view, view at (%d,%d)%s", p ? "4:3" : "cropped", mir_x, mir_y,
        mir_gpu ? ", native resolution" : "");
}

static void place_sync(void)
{
    int v = place_want();
    if (mpl_crop_off) { mpl_view43 = v; return; }
    if (!mpl[1].ok) v = 0;
    if (v != mpl_cur) place_use(v);
}

// mirror_prep and mir1_prep for both placements: masks per placement, the union of both glass areas
// punched out of the dash, and three cover shapes (both glass areas; the other placement's glass only, x2)
static void mirror_prep2(void)
{
    mir_ok = 0; mir1_ok = 0;
    mpl[0].ok = mpl[1].ok = 0;
    u8 *s = mirshp;
    int dy = mpl_dy;
    if (!s || s[0] != 0x7b) { LOG("  mirror: none (3dfx mirror box kept)"); return; }
    int w = (int)sh_w(s), h = (int)sh_h(s);
    u8 *s1 = mir1shp && mir1shp[0] == 0x7b && sh_w(mir1shp) <= 256 && sh_h(mir1shp) <= 256 ? mir1shp : 0;
    if (w < 2 || h < 2 || w > 256 || h + dy > 256) {
        // too tall for one cover tile: the lowered mirror in both views, as before Release 9
        LOG("  mirror: frame %dx%d with %d rows between the placements, lowered in both views", w, h, dy);
        shape_lower(s, dy);
        if (s1) shape_lower(s1, dy);
        mpl_dy = 0;
        mirror_prep();
        mir1_prep();
        return;
    }
    mf_w = w; mf_h = h;
    ult_memset(hist, 0, sizeof hist);
    for (int i = 0; i < w * h; i++) hist[s[16 + i]]++;
    int best = 0;
    for (int i = 0; i < 255; i++) if (hist[i] > hist[best]) best = i;      // 255 = transparent
    if (!hist[best]) { LOG("  mirror: none (3dfx mirror box kept)"); return; }
    glass = best;
    gx0 = 99999; gy0 = 99999; gx1 = -1; gy1 = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (s[16 + y * w + x] == (u32)glass) {
                if (x < gx0) gx0 = x;
                if (x > gx1) gx1 = x;
                if (y < gy0) gy0 = y;
                if (y > gy1) gy1 = y;
            }
    wheel_pos(s);
    mpl_ax = mt_sx; mpl_ay = mt_sy;
    int lw = 0, lh = 0, lx = 0, ly = 0;
    if (s1) { wheel_pos(s1); lx = mt_sx; ly = mt_sy; lw = (int)sh_w(s1); lh = (int)sh_h(s1); }
    for (int p = 0; p < 2; p++) {
        int oy = p ? 0 : dy;
        mf_x = mpl_ax; mf_y = mpl_ay + oy;
        int vx = gx1 + mf_x + 1 - MIR_W;
        if (vx < 0) vx = 0;
        if (vx > 640 - MIR_W) vx = 640 - MIR_W;
        mir_x = vx;
        int vy = ((gy0 + gy1 + 1) >> 1) + mf_y - MIR_H / 2;
        if (vy < 0) vy = 0;
        if (vy > 480 - MIR_H) vy = 480 - MIR_H;
        mir_y = vy;
        mirror_pad_prep(s, w, h);
        for (int r = 0; r < MIR_H; r++)
            for (int c = 0; c < MIR_W; c++) {
                int i = r * MIR_W + c;
                mmask[i] = 0;
                int x = mir_x + c - mf_x, y = mir_y + r - mf_y;
                if (x < 0 || x >= w || y < 0 || y >= h) continue;
                if (s[16 + y * w + x] == (u32)glass) mmask[i] = 1;
            }
        mir1_ok = 0; nlglass = 0;
        if (s1) {
            m1_x = lx; m1_y = ly + oy; m1_w = lw; m1_h = lh;
            for (int r = 0; r < MIR_H; r++)
                for (int c = 0; c < MIR_W; c++) {
                    int i = r * MIR_W + c;
                    lmask[i] = 0;
                    int x = c - m1_x, y = mir_y + r - m1_y;
                    if (x < 0 || x >= lw || y < 0 || y >= lh) continue;
                    if (s1[16 + y * lw + x] != (u32)glass) continue;
                    lmask[i] = 1;
                    nlglass++;
                }
            mir1_ok = 1;
        }
        place_store(p);
        mpl[p].ok = 1;
        LOG("  mirror, %s view: glass top-left (%d,%d), view at (%d,%d)%s", p ? "4:3" : "cropped",
            gx0 + mf_x, gy0 + mf_y, mir_x, mir_y, s1 ? ", left mirror mir1" : "");
    }
    // cover shapes over the region both frames span, at the art's position
    int H = h + dy;
    u8 *cv[3] = { covershp, con_shp[0], con_shp[1] };
    for (int k = 0; k < 3; k++) {
        *(u32 *)(cv[k] + 0) = 0x7b;
        *(unsigned short *)(cv[k] + 4) = (unsigned short)w;
        *(unsigned short *)(cv[k] + 6) = (unsigned short)H;
        *(u32 *)(cv[k] + 8) = *(u32 *)(s + 8);
        *(u32 *)(cv[k] + 12) = *(u32 *)(s + 12);
    }
    ncover_px = 0;
    mpl[0].con_px = mpl[1].con_px = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < w; x++) {
            int i = y * w + x;
            covershp[16 + i] = con_shp[0][16 + i] = con_shp[1][16 + i] = 0xff;
            int g1 = y < h && s[16 + y * w + x] == (u32)glass;               // the art's glass
            int g0 = y >= dy && s[16 + (y - dy) * w + x] == (u32)glass;      // the lowered glass
            if (!g0 && !g1) continue;
            u32 sy = (u32)(mpl_ay + y), sx = (u32)(mpl_ax + x);
            if (sy >= 480 || sx >= 640) continue;
            u8 *d = dashshp + 16 + sy * 640 + sx;
            if (*d == 0xff) continue;
            covershp[16 + i] = *d;
            if (!g0) { con_shp[0][16 + i] = *d; mpl[0].con_px++; }
            if (!g1) { con_shp[1][16 + i] = *d; mpl[1].con_px++; }
            *d = 0xff;                                                       // dash: both glass areas transparent
            ncover_px++;
        }
    for (int i = 0; i < w * h; i++) if (s[16 + i] == (u32)glass) s[16 + i] = 0xff;   // frame: glass transparent
    if (s1) for (int i = 0; i < lw * lh; i++) if (s1[16 + i] == (u8)glass) s1[16 + i] = 0xff;
    mir_ok = 1;
    LOG("  mirror: glass index %d, dash pixels under either glass %d (cover over the other glass: cropped %d, 4:3 %d)",
        glass, ncover_px, mpl[0].con_px, mpl[1].con_px);
}

static int one_tile(u8 *s, int *first, int *n)
{
    *first = ntiles; *n = 0;
    if (tex_free() < (u32)TILE_BYTES) return 0;
    small_tile(s);
    *n = ntiles - *first;
    return *n == 1;
}

// frame, covers and the McLaren F1's left mirror for both placements; the cropped view's first
static void mirror_tiles2(void)
{
    if (!mir_ok) return;
    int dy = mpl_dy;
    u8 *s1 = mir1_ok ? mir1shp : 0;
    cover_first = ncover = 0;
    for (int p = 0; p < 2; p++) {
        if (!p) { shape_lower(mirshp, dy); if (s1) shape_lower(s1, dy); }
        else { shape_lower(mirshp, -dy); if (s1) shape_lower(s1, -dy); }
        place_load(p);
        ncon = 0; con_first = 0; nmir1 = 0;
        int ok = one_tile(mirshp, &mirf_first, &nmirf);
        if (ok && !p && ncover_px) ok = one_tile(covershp, &cover_first, &ncover);
        if (ok && mpl[p].con_px) ok = one_tile(con_shp[p], &con_first, &ncon);
        if (ok && mir1_ok && !one_tile(s1, &mir1_first, &nmir1)) { mir1_ok = 0; nmir1 = 0; }
        if (!ok) {
            mpl[p].ok = 0;
            if (!p) { mir_ok = 0; LOG("  mirror: none (3dfx mirror box kept)"); return; }
            LOG("  mirror: no texture memory for the 4:3 view's placement, the cropped view's in both views");
            break;
        }
        place_store(p);
        LOG("  mirror, %s view: frame tiles=%d cover tiles=%d left mirror tiles=%d", p ? "4:3" : "cropped",
            nmirf, p ? ncon : ncover + ncon, nmir1);
    }
}

static void mirror_gpu_prep2(void)
{
    mir_gpu = 0;
    mpl_cur = -1;
    if (!mir_ok) return;
    if (!g_mfound) {
        HMODULE h = GetModuleHandleA("nfs2glide.dll");
        if (h) {
            g_mmask = (mir_mask_fn)GetProcAddress(h, "nfs2glide_mirror_mask");
            g_msave = (mir_step_fn)GetProcAddress(h, "nfs2glide_mirror_save");
            g_mrest = (mir_step_fn)GetProcAddress(h, "nfs2glide_mirror_restore");
        }
        g_mfound = g_mmask && g_msave && g_mrest ? 1 : -1;
    }
    for (int p = 0; p < 2 && g_mfound > 0; p++) {
        if (!mpl[p].ok) continue;
        place_load(p);
        MirPlace *m = &mpl[p];
        int x0 = mir1_ok ? 0 : mir_x - mpad, w = mir_x + MIR_W - x0;
        u8 *g = m->gmask;
        ult_memset(g, 0, sizeof m->gmask);
        for (int r = 0; r < MIR_H; r++)
            for (int x = x0; x < x0 + w; x++) {
                int c = x - mir_x, v = 0;
                if (c >= 0) v = mmask[r * MIR_W + c] ? 2 : 0;
                else if (c >= -mpad) v = pmask[r * MAXPAD + c + mpad] ? 3 : 0;
                else if (mir1_ok && x < MIR_W) v = lmask[r * MIR_W + x] ? 4 : 0;
                g[r * w + x - x0] = (u8)v;
            }
        int grown = 0;
        for (int r = 0; r < MIR_H; r++)
            for (int x = x0; x < x0 + w; x++) {
                if (g[r * w + x - x0] || !covered(x, mir_y + r)) continue;
                int c = x - mir_x, reg = c >= 0 ? 2 : c >= -mpad ? 3 : (mir1_ok && x < MIR_W) ? 4 : 0;
                if (!reg) continue;
                int hit = 0;
                for (int ddy = -1; ddy <= 1 && !hit; ddy++)
                    for (int ddx = -1; ddx <= 1 && !hit; ddx++) {
                        int rr = r + ddy, xx = x + ddx;
                        if (rr < 0 || rr >= MIR_H || xx < x0 || xx >= x0 + w) continue;
                        if (g[rr * w + xx - x0] == reg) hit = 1;
                    }
                if (hit) { g[r * w + x - x0] = (u8)(reg | 0x80); grown++; }
            }
        for (int i = 0; i < w * MIR_H; i++) g[i] &= 0x7f;
        m->g_x0 = x0; m->g_w = w; m->g_grown = grown;
        LOG("  mirror, %s view: native resolution mask %dx%d at (%d,%d), %d pixels grown under the frame",
            p ? "4:3" : "cropped", w, MIR_H, x0, mir_y, grown);
    }
    int v = place_want();
    if (!mpl[1].ok) v = 0;
    mir_gpu = g_mfound > 0;             // place_use sends the mask
    place_use(v);
}

// returns 0 when the mirror could not be put on its glass this frame (the dash then covers the glass)
static int mirror_restore(void)
{
    if (mir_gpu_now) {                          // native resolution, on the GPU
        mir_gpu_now = 0;
        if (g_mrest()) return 1;
        // refused (the render size changed since the save, for example at Alt+Enter): no forward view was
        // kept for the LFB copies, so this frame shows the dash over the glass instead of the mirror
        static int logged;
        if (!logged++) LOG("mirror: restore refused by nfs2glide.dll, dash over the glass for that frame");
        return 0;
    }
    thrash_lfbread(mir_x, mir_y, MIR_W, MIR_H, mbuf);
    mirror_pad_fill();
    if (mir1_ok) {
        thrash_lfbread(0, mir_y, MIR_W, MIR_H, lbuf);
        for (int i = 0; i < MIR_W * MIR_H; i++) if (lmask[i]) lbuf[i] = mbuf[i];
        thrash_lfbwrite(0, mir_y, MIR_W, MIR_H, lbuf);
    }
    for (int i = 0; i < MIR_W * MIR_H; i++) if (!mmask[i]) mbuf[i] = sbuf[i];
    thrash_lfbwrite(mir_x, mir_y, MIR_W, MIR_H, mbuf);
    return 1;
}

// ---- build (first cockpit frame after race setup) ----
extern "C" void ult_io_report(const char *what);
static void dash_build(void)
{
    ult_io_report("race load");
    mt_ts = 256;
    ncaps = ngear = dig_ok = white_ok = mir_ok = nmirf = ncover = nhd = nmir1 = mir1_ok = 0;
    mir_gpu = mir_gpu_now = 0;
    ncon = con_first = 0; con_now = 0; mpl_cur = -1; mpl_view43 = 0;
    state = 3;
    ntiles = 0;
    wheel_tiles_ok = wheel_all = 0;
    u8 *d = dashshp;
    LOG("build: dash type=%02x w=%d h=%d", d[0], sh_w(d), sh_h(d));
    reason = 1;
    if (d[0] != 0x7b || sh_w(d) != 640 || sh_h(d) != 480) goto fail;
    if (cartype == RECOL_CAR) recolour(palshp);         // car 5: dash palette to the car's paint
    {   // the 3dfx mirror box kept in front of the dash (nfs2glide.dll only)
        HMODULE h = GetModuleHandleA("nfs2glide.dll");
        g_boxkeep = h ? (box_keep_fn)GetProcAddress(h, "nfs2glide_box_keep") : 0;
    }
    mirror_drop();                                       // widescreen: per car, below the top bar
    if (mpl_dy) mirror_prep2();                          // both cockpit views: two placements
    else {
        mirror_prep();                                   // punches glass out of the dash before tiling
        mir1_prep();
    }
    mt_sx = mt_sy = 0;
    ndash_need = count_tiles(dashshp);
    reason = 3;
    if (!ndash_need) goto fail;
    {
        u32 fr = tex_free(), need = (u32)ndash_need * TILE_BYTES;
        LOG("  dash: free=%08x need=%08x", fr, need);
        reason = 4;
        if (need > fr) goto fail;
    }
    conv_begin();
    mt_sx = mt_sy = 0;
    mt_skip = 1;
    make_tiles(dashshp);
    ndash = ntiles;
    needles_setup();
    caps_setup();
    gear_setup();
    digital_setup();
    if (mpl_dy) {
        mirror_tiles2();
        mirror_gpu_prep2();
    } else {
        mirror_tiles();
        mir1_tiles();
        mirror_gpu_prep();
    }
    hd_tiles();
    mt_ts = 256;
    // ---- wheel: every frame the same size; tiles never skipped ----
    if (wheel_ok && wheel_shp[10][0] == 0x7b) {
        const u8 *c = wheel_shp[10];                     // 00cc
        wheel_cnt = (int)(((sh_w(c) + 255) >> 8) * ((sh_h(c) + 255) >> 8));
        int total = wheel_cnt * NWHEEL;
        if (!((u32)(ntiles + total) > (u32)MAXTILES)) {
            u32 fr = tex_free(), need_all = (u32)total * TILE_BYTES, need_one = (u32)wheel_cnt * TILE_BYTES;
            LOG("  wheel: free=%08x need all=%08x need one=%08x", fr, need_all, need_one);
            if (need_all <= fr) {
                wheel_first = ntiles;
                int i;
                for (i = 0; i < NWHEEL; i++) {
                    const u8 *s = wheel_shp[i];
                    if (*(const unsigned short *)(s + 4) != *(const unsigned short *)(c + 4) ||
                        *(const unsigned short *)(s + 6) != *(const unsigned short *)(c + 6) || s[0] != 0x7b) break;
                    wheel_pos(s);
                    mt_skip = 0;
                    make_tiles(s);
                }
                if (i == NWHEEL) {
                    wheel_tiles_ok = 1;
                    wheel_all = 1;
                    nwheel_tiles = wheel_cnt * NWHEEL;
                    LOG("  wheel: %d tiles per frame, %d tiles total", wheel_cnt, nwheel_tiles);
                } else LOG("  wheel: frame %d has a different size/type, wheel disabled", i);
            } else if (need_one <= fr) {
                // centred frame only: built once, used for every angle (frame 10 lands on it)
                int first = ntiles;
                wheel_pos(c);
                mt_skip = 0;
                make_tiles(c);
                wheel_first = first - wheel_cnt * 10;
                wheel_tiles_ok = 1;
                nwheel_tiles = wheel_cnt;
                LOG("  wheel: memory for centred frame only");
            }
        }
    }
    conv_end();
    state = 2;
    LOG("  ready: dash tiles=%d total tiles=%d", ndash, ntiles);
    return;
fail:
    state = 3;
    LOG("  FAILED reason=%d (1 bad shape, 3 no tiles, 4 texture memory)", reason);
}

// ---- race setup ----
#ifdef ULT_DEBUG
static int g_testcrash;          // ultnfs2se_testcrash.txt present: crash on the first cockpit frame
#endif

#ifdef ULT_DEBUG
// cockpit state for crash reports
void ult_dash_report(char *buf, int n)
{
    (void)n;
    wsprintfA(buf, "state %d, car type %lu, tiles %d (dash %d, wheel %d), dash file %08lx, hd file %08lx, mirror %d, needles %d",
              state, (unsigned long)cartype, ntiles, ndash, nwheel_tiles, (unsigned long)archive, (unsigned long)hd_arch, mir_ok, needles_ok);
}
#endif

#if defined(ULT_DEBUG) && !defined(ULT_TEST)
// ---- test verification (debug build): what each race was, and a summary at exit ----
// So a playthrough can be checked from the log alone. Left out of test builds (ULT_TEST), whose
// dashlog.txt is compared line for line with earlier builds that had no such lines.
static const char *const s_tracks[] = { "Proving Grounds", "?", "Outback", "Pacific Spirit",
    "Last Resort", "North Country", "Mediterraneo", "Mystic Peaks", "Monolithic Studios" };
// car type = index of the model table at 0x4d22a4 (MCF1 FF50 F355 GT90 IDGO MACH JAGR LGT1 ESPR NAZC CALA ISDE)
static const char *const s_cars[] = { "McLaren F1", "Ferrari F50", "Ferrari 355", "Ford GT90",
    "Ford Indigo", "Ford Mustang Mach III", "Jaguar XJ220", "Lotus GT1", "Lotus Esprit V8",
    "Italdesign Nazca C2", "Italdesign Cala", "Isdera Commendatore 112i" };
static u32 s_races, s_track_seen, s_car_seen, s_mirrored_races, s_reverse_races, s_split_races, s_in_race;
// Quitting from the in-race menu frees the race (dash unload) shortly before the game exits (about
// 1 s on Windows 11, nearer 2 s on a slow Windows 98 machine); from the main menu, the last race
// ended well before (the menus load and the quit is confirmed first).
#define INRACE_QUIT_MS 5000
static DWORD s_unload_tick; static int s_unloaded;

static void race_log(void)
{
    // Dash set-up is called at 0x461c86, after race set-up (0x461c59) has read the track
    // number (written at 0x44555d), so it is current here.
    u32 tr = GAME_U32(G_TRACK), split = GAME_U32(G_SPLIT) == 1, mir = GAME_U32(G_MIRRORED) != 0;
    u32 rev = GAME_U32(G_REVERSE) != 0;
    u32 car = GAME_U32(G_CARTAB + GAME_U32(G_SLOT) * 64);
    s_races++; s_in_race = 1;
    if (tr < 32) s_track_seen |= 1u << tr;
    if (car < 32) s_car_seen |= 1u << car;
    if (mir) s_mirrored_races++;
    if (rev) s_reverse_races++;
    if (split) s_split_races++;
    LOG("race %d: track %d (%s)%s%s, car type %d (%s), %s", s_races, tr, tr < 9 ? s_tracks[tr] : "?",
        rev ? ", reverse" : "", mir ? ", mirrored" : "", car, car < 12 ? s_cars[car] : "not a cockpit car",
        split ? "split screen" : "one player");
    // The race set-up words around the track number, raw, for identifying more of them by comparing
    // runs (0x50fff8 reverse and 0x50fffc mirrored are confirmed).
    LOG("  set-up words 50ffc4..50fffc: %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x",
        GAME_U32(0x50ffc4u), GAME_U32(0x50ffc8u), GAME_U32(0x50ffccu), GAME_U32(0x50ffd0u),
        GAME_U32(0x50ffd4u), GAME_U32(0x50ffd8u), GAME_U32(0x50ffdcu), GAME_U32(0x50ffe0u),
        GAME_U32(0x50ffe4u), GAME_U32(0x50ffe8u), GAME_U32(0x50ffecu), GAME_U32(0x50fff0u),
        GAME_U32(0x50fff4u), GAME_U32(0x50fff8u), GAME_U32(0x50fffcu));
    // Force feedback state and the control mappings it is decided from (one player: ten words; split
    // screen: ten pairs, player 1 then player 2), raw, for working out which car gets the effects.
    LOG("  force: devices %x, on %x, car %08x (cars %08x %08x), strength %d",
        GAME_U32(0x4d7708u), GAME_U32(0x4d770cu), GAME_U32(0x4d7728u), GAME_U32(0x50fad8u), GAME_U32(0x50fadcu),
        GAME_U32(0x510ca4u) & 0xff);
    LOG("  controls, one player: %x %x %x %x %x %x %x %x %x %x",
        GAME_U32(0x510bdcu), GAME_U32(0x510be0u), GAME_U32(0x510be4u), GAME_U32(0x510be8u), GAME_U32(0x510becu),
        GAME_U32(0x510bf0u), GAME_U32(0x510bf4u), GAME_U32(0x510bf8u), GAME_U32(0x510bfcu), GAME_U32(0x510c00u));
    LOG("  controls, split screen (player 1, player 2): %x %x, %x %x, %x %x, %x %x, %x %x, %x %x, %x %x, %x %x, %x %x, %x %x",
        GAME_U32(0x510c04u), GAME_U32(0x510c08u), GAME_U32(0x510c0cu), GAME_U32(0x510c10u), GAME_U32(0x510c14u),
        GAME_U32(0x510c18u), GAME_U32(0x510c1cu), GAME_U32(0x510c20u), GAME_U32(0x510c24u), GAME_U32(0x510c28u),
        GAME_U32(0x510c2cu), GAME_U32(0x510c30u), GAME_U32(0x510c34u), GAME_U32(0x510c38u), GAME_U32(0x510c3cu),
        GAME_U32(0x510c40u), GAME_U32(0x510c44u), GAME_U32(0x510c48u), GAME_U32(0x510c4cu), GAME_U32(0x510c50u));
}

static void names_of(u32 mask, const char *const *names, u32 count, char *out, int cap)
{
    // no new imports (build/win98_imports.txt): plain copying
    int n = 0;
    for (u32 i = 0; i < 32; i++) {
        if (!(mask & (1u << i))) continue;
        const char *nm = i < count ? names[i] : "?";
        int len = 0;
        while (nm[len]) len++;
        if (n + len + 8 >= cap) { const char *e = ", ..."; while (*e) out[n++] = *e++; break; }
        if (n) { out[n++] = ','; out[n++] = ' '; }
        for (int k = 0; k < len; k++) out[n++] = nm[k];
    }
    if (!n) { const char *e = "none"; while (*e) out[n++] = *e++; }
    out[n] = 0;
}

// Called by the game's ExitProcess hook (crash.cpp), debug build only.
extern "C" void ult_dash_summary(const char *ended)
{
    char tracks[200], cars[300];
    names_of(s_track_seen, s_tracks, 9, tracks, sizeof tracks);
    names_of(s_car_seen, s_cars, 12, cars, sizeof cars);
    ult_log("session summary: %lu race(s) (%lu reverse, %lu mirrored, %lu split screen); %s", (unsigned long)s_races,
            (unsigned long)s_reverse_races, (unsigned long)s_mirrored_races, (unsigned long)s_split_races,
            ended ? ended : (s_in_race || (s_unloaded && GetTickCount() - s_unload_tick < INRACE_QUIT_MS))
                    ? "quit during a race (in-race menu)" : "quit from the front end (main menu)");
    ult_log("session summary: tracks: %s", tracks);
    ult_log("session summary: cars: %s", cars);
}
#endif

static void dash_setup(void);
extern "C" void ult_dash_setup(void)
{
    ULT_WHERE("dash setup");
#ifdef ULT_DEBUG
    g_testcrash = GetFileAttributesA("ultnfs2se_testcrash.txt") != (DWORD)-1;
#endif
    ult_night_race_setup();
    dash_setup();
    ULT_WHERE(0);
}

static void dash_setup(void)
{
    state = 0; wheel_ok = 0; last_hook = -1; drawn = 0; last_frame = -1; needles_ok = 0;
    LOG("setup: split=%d slot=%d", GAME_U32(G_SPLIT), GAME_U32(G_SLOT));
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
    race_log();
#endif
    if (GAME_U32(G_SPLIT) == 1) return;
    u32 t = GAME_U32(G_CARTAB + GAME_U32(G_SLOT) * 64);
    LOG("  car type=%d", t);
    cartype = t;
    if (t >= 12) return;
    game_sprintf(pathbuf, (const char *)G_STR_FMT, GAME_U32(G_PATHPFX), t);
    LOG("  path=%s", pathbuf);
    u32 a = game_loadfile(pathbuf);
    LOG("  load -> %08x", a);
    if (!a) return;
    archive = a;
    dashshp = game_findshape(archive, (const char *)G_STR_DASH);
    palshp = game_findshape(archive, (const char *)G_STR_PAL);
    LOG("  dash=%08x !pal=%08x", (u32)dashshp, (u32)palshp);
    if (!dashshp || !palshp) return;
    // wheel frames, in the software version's order: 04cw 12cw 18cw 27cw 38cw 04cc 12cc 18cc 27cc 38cc 00cc
    wheel_ok = 1;
    for (int i = 0; i < NWHEEL; i++) {
        wheel_shp[i] = game_findshape(archive, wheel_names[i]);
        if (!wheel_shp[i]) wheel_ok = 0;
    }
    LOG("  wheel frames found=%d", wheel_ok);
    cap_shp[0] = game_findshape(archive, (const char *)G_STR_BIT1);
    cap_shp[1] = game_findshape(archive, (const char *)G_STR_BIT2);
    mir_ok = 0;
    mir_fresh = 0;
    // Lotus GT1: separate HD file with the body panels ext0 / ext1
    hd_ext[0] = hd_ext[1] = 0;
    hd_pal = 0;
    hd_arch = 0;
    if (cartype == HD_CAR) {
        game_sprintf(pathbuf, (const char *)G_STR_HDFMT, GAME_U32(G_PATHPFX), cartype);
        hd_arch = game_loadfile(pathbuf);
        if (hd_arch) {
            hd_ext[0] = game_findshape(hd_arch, str_ext0);
            hd_ext[1] = game_findshape(hd_arch, str_ext1);
            hd_pal = game_findshape(hd_arch, str_hdpal);
        }
        LOG("  hd file %s -> %08x, ext0=%08x ext1=%08x palette=%08x", pathbuf, hd_arch,
            (u32)hd_ext[0], (u32)hd_ext[1], (u32)hd_pal);
    }
    mirshp = game_findshape(archive, str_mirr);
    mir1shp = 0;
    if (cartype == MIR1_CAR) mir1shp = game_findshape(archive, str_mir1);
    // gear readout shapes: r n 1 2 3 4 5 6
    gear_found = 0;
    if (cartype == GEAR_CAR)
        for (int i = 0; i < NGEAR; i++) {
            gear_shp[i] = game_findshape(archive, gear_names[i]);
            if (gear_shp[i]) gear_found++;
        }
    LOG("  gear shapes found=%d", gear_found);
    // digital dash shapes: dig0..dig9, digN, digR, digC, tach
    dig_found = 0;
    if (cartype == DIG_CAR) {
        for (int i = 0; i < NDIG; i++) {
            dig_shp[i] = game_findshape(archive, dig_names[i]);
            if (dig_shp[i]) dig_found++;
        }
        LOG("  digital shapes found=%d", dig_found);
    }
    state = 1;
}

// ---- race end: free the dash files ----
// The 3dfx game still calls the cockpit's race-end unload, but its body was emptied. Without this,
// every race leaked the dash file (about 1.1 to 1.4 MB) until a later race load ran out of memory.
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
void ult_wide_race_end(void);   // wide.cpp: render pool peak of the race
void ult_world_race_end(void);  // debug/worldmeasure.cpp: track blocks, slots and cars of the race
#endif
extern "C" { void (*g_ult_ck_race_end)(void); }   // ckview.cpp (Windows NT): the cockpit view kept
extern "C" void ult_dash_unload(void)
{
    ULT_WHERE("dash unload");
    LOG("unload: dash %08x hd %08x", archive, hd_arch);
    LOG("unload: force on %x, car %08x (cars %08x %08x)", GAME_U32(0x4d770cu), GAME_U32(0x4d7728u), GAME_U32(0x50fad8u), GAME_U32(0x50fadcu));
#if defined(ULT_DEBUG) && !defined(ULT_TEST)
    s_in_race = 0;
    s_unload_tick = GetTickCount(); s_unloaded = 1;
    ult_wide_race_end();
    ult_world_race_end();
#endif
    state = 0;                                  // nothing may use the files from here on
    mir_ok = 0;
    mpl_dy = mpl_crop_off = 0; ncon = 0; con_now = 0; mpl_cur = -1;
    if (g_ult_ck_race_end) g_ult_ck_race_end();
    if (archive) { game_free(archive); archive = 0; }
    if (hd_arch) { game_free(hd_arch); hd_arch = 0; }
    dashshp = palshp = 0;
    ult_night_race_end();
    ULT_WHERE(0);
}

// ---- every frame, before the HUD ----
static void dash_draw(void);
extern "C" int ult_wide_active(void);
extern "C" int ult_wide_cockpit_begin(void);
extern "C" void ult_wide_cockpit_end(void);
extern "C" void ult_dash_draw(void)
{
    ULT_WHERE("dash draw");
    int wide = ult_wide_cockpit_begin();        // widescreen: the cockpit's own layer (wide.cpp); 0 otherwise
    dash_draw();
    if (wide) ult_wide_cockpit_end();
    ULT_WHERE(0);
}

static void dash_draw(void)
{
    mir_now = mir_fresh;                        // set by mirror_pos earlier this frame
    mir_fresh = 0;
    int key = (int)((u32)GAME_U8(G_CAMMODE0) << 8 | (u32)state | GAME_U32(G_SPLIT) << 16);
    if (key != last_hook) {
        last_hook = key;
        LOG("hook: state=%d cammode=%d split=%d", state, (u32)GAME_U8(G_CAMMODE0), GAME_U32(G_SPLIT));
    }
    if (state == 1) {
        dash_build();
        // widescreen: this frame's 3D view was set up before the dash existed (no drop-down, no cockpit
        // layer), so the dash is first drawn on the next frame, in its own layer
        if (ult_wide_active()) return;
    }
    if (state != 2 || GAME_U32(G_SPLIT) == 1 || GAME_U8(G_CAMMODE0) != 0) return;
    if (!drawn) {
        drawn = 1;
        LOG("draw: first cockpit frame, dash tiles=%d wheel tiles=%d", ndash, nwheel_tiles);
#ifdef ULT_DEBUG
        if (g_testcrash) { LOG("test crash (ultnfs2se_testcrash.txt)"); *(volatile int *)0 = 1; }
#endif
    }
    thrash_clip(0, 0, 640, 480);
    thrash_setstate(ST_DEPTH, 0);
    if (mir_now && !mirror_restore()) mir_now = 0;   // the forward view back around the glass
    // the 3dfx mirror box in the cropped view of a car whose cockpit mirror is hidden there (the Mustang at
    // 21:9 and wider): its picture kept over the dash; other cars as before
    int box_kept = !mir_now && mpl_crop_off && !mpl_view43 && g_boxkeep && g_boxkeep(0);
    draw_tiles(tiles, ndash);
    if (!mir_now && ncover) draw_tiles(&tiles[cover_first], ncover);   // dash under the glass
    if (mir_now && ncon) draw_tiles(&tiles[con_first], ncon);           // dash under the other placement's glass
    if (nhd) draw_tiles(&tiles[hd_first], nhd);                         // Lotus GT1 body panels
    u8 *car = (u8 *)GAME_U32(G_CAMCAR0);
    if (needles_ok && car) draw_needles(car);
    if (ncaps) draw_tiles(&tiles[caps_first], ncaps);
    if (ngear == NGEAR && car) {
        u32 g = car[CAR_GEAR];
        if (g < NGEAR) draw_tiles(&tiles[gear_first + g], 1);
    }
    if (dig_ok && car) draw_digital(car);
    if (mir_now && nmirf) {                     // mirror frames, only while the mirror is on
        draw_tiles(&tiles[mirf_first], nmirf);
        if (nmir1) draw_tiles(&tiles[mir1_first], nmir1);
    }
    if (wheel_tiles_ok && car) {
        int f = wheel_frame(*(int *)(car + CAR_STEER)) - 2;
        if (!wheel_all) f = 10;                 // only 00cc was built
        if (f != last_frame) last_frame = f;
        draw_tiles(&tiles[wheel_first + f * wheel_cnt], wheel_cnt);
    }
    if (box_kept) g_boxkeep(1);                 // the mirror box's picture back over the dash
    thrash_setstate(ST_DEPTH, 2);
}

// ---- mirror hooks ----
// the mirror-position stub (eax, edx, ebx = out x offset, y offset, unused)
extern "C" void ult_mirror_pos(int *ox, int *oy, int *oz)
{
    *ox = 0; *oy = 0; *oz = 0;
    if (!mirror_active()) return;
    ULT_WHERE("mirror position");
    *ox = mir_x - MIR_X0;
    *oy = mir_y - MIR_Y0;
    mir_gpu_now = mir_gpu && g_msave();        // native resolution: saved on the GPU
    if (!mir_gpu_now) thrash_lfbread(mir_x, mir_y, MIR_W, MIR_H, sbuf);
    mir_fresh = 1;
    ULT_WHERE(0);
}

// the mirror view's clear rect: xy[0] = x, xy[1] = y (the size stays 150x70)
extern "C" void ult_mirror_rect(int *xy)
{
    xy[0] = MIR_X0; xy[1] = MIR_Y0;
    if (mirror_active()) { xy[0] = mir_x; xy[1] = mir_y; }
}

extern "C" int ult_mirror_active(void) { return mirror_active(); }
// the dash is drawn this frame (cockpit camera, one player, built), for the widescreen drop-down
extern "C" int ult_dash_shown(void) { return state == 2 && GAME_U32(G_SPLIT) != 1 && GAME_U8(G_CAMMODE0) == 0; }

// ---- hook entry stubs (register interfaces of the patched sites) ----
volatile u32 g_fn_border = G_BORDER;
volatile u32 g_fn_hud_layer2 = G_HUD_LAYER2;
__asm__(
    ".intel_syntax noprefix\n"
    // race setup stub "ret" -> jmp here
    ".globl _ult_dash_setup_entry\n"
    "_ult_dash_setup_entry:\n"
    "    pushad\n"
    "    call _ult_dash_setup\n"
    "    popad\n"
    "    ret\n"
    // race-end cockpit unload stub "ret" -> jmp here
    ".globl _ult_dash_unload_entry\n"
    "_ult_dash_unload_entry:\n"
    "    pushad\n"
    "    call _ult_dash_unload\n"
    "    popad\n"
    "    ret\n"
    // frame layer 2 call -> call here; draw, then the original call
    ".globl _ult_dash_hook_entry\n"
    "_ult_dash_hook_entry:\n"
    "    pushad\n"
    "    call _ult_dash_draw\n"
    "    popad\n"
    "    jmp  dword ptr [_g_fn_hud_layer2]\n"
    // mirror position (eax, edx, ebx = out pointers)
    ".globl _ult_mirror_pos_entry\n"
    "_ult_mirror_pos_entry:\n"
    "    pushad\n"
    "    push ebx\n"
    "    push edx\n"
    "    push eax\n"
    "    call _ult_mirror_pos\n"
    "    add  esp, 12\n"
    "    popad\n"
    "    ret\n"
    // mirror clear rect constants -> call here
    ".globl _ult_mirror_rect_entry\n"
    "_ult_mirror_rect_entry:\n"
    "    sub  esp, 8\n"
    "    push esp\n"
    "    call _ult_mirror_rect\n"
    "    add  esp, 4\n"
    "    pop  eax\n"
    "    pop  edx\n"
    "    mov  ebx, 150\n"
    "    mov  ecx, 70\n"
    "    ret\n"
    // 3dfx mirror border call (esi = list) -> call here
    ".globl _ult_border_entry\n"
    "_ult_border_entry:\n"
    "    pushad\n"
    "    call _ult_mirror_active\n"
    "    test eax, eax\n"
    "    popad\n"
    "    jz   1f\n"
    "    mov  dword ptr [esi], 0\n"
    "    mov  dword ptr [esi + 4], 0\n"
    "    mov  eax, esi\n"
    "    ret\n"
    "1:  jmp  dword ptr [_g_fn_border]\n"
    ".att_syntax\n");
