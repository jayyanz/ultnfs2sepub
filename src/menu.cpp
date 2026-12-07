// The options menu (Release 9), Windows NT only: native pages in the game's own front end.
//
// The game's front end is table-driven: a page is a small structure with a list of items, each item names a
// text record (whose record also gives the item's place on the screen) and, for a choice, the byte it
// changes and a list of value texts. We add pages and items of our own, in this DLL's memory, and text
// records of our own appended to our copy of the game's TEXT table; the game's page code then draws them,
// moves the cursor, steps the values and handles DONE, CANCEL, Esc, the mouse and the controller exactly
// as on its own pages. EA's files are not changed. Our words are all in menu_text.h.
//
// Sites (each checked before anything is written):
//   TEXT table load and the two frees      our table in the game's pointer; the game frees its own
//   the page engine's handler call         our code before and after each visit of our pages
//   handler 0's item code call, key read   our code sees each key on our pages (settings, countdown)
//   the options page's "graphics" item     our copy of the graphics page (the game's items, then ours)
//   handler 2's "back from graphics" test  our copy, so the options page keeps its art when coming back
#include "common.h"
#include "menu_settings.h"
#include "menu_text.h"

#define M_TEXT_PTR   0x4d29ccu   // the TEXT table pointer
#define M_LANG       0x510bcbu   // the game's language (0 to 5)
#define M_GFX_PAGE   0x4d17c4u   // the graphics page
#define M_OPT_GFX    0x4d1908u   // the options page's "graphics" item (target at +4)
#define M_H2_GFX     0x40c1ecu   // handler 2: "came back from the graphics page" compare, imm32
#define M_LOAD_SET   0x41b78eu   // TEXT loader: mov [0x4d29cc], eax
#define M_LOAD_FREE  0x41b74fu   // TEXT loader: mov ecx, [0x4d29cc] (the previous table, freed)
#define M_FREE_READ  0x41b632u   // TEXT free: mov edx, [0x4d29cc]
#define M_ENGINE     0x40f65cu   // page engine: call [edx*4 + 0x4d1fac]
#define M_H0_ITEMS   0x4102e7u   // handler 0: call 0x410414 (the item code)
#define M_H0_KEY     0x4102c8u   // handler 0: call 0x405950 (read a menu key)
#define M_ITEM_CODE  0x410414u
#define M_READ_KEY   0x405950u
#define M_CTL_PAGE   0x4d16b4u   // the controls page
#define M_OPT_CTL    0x4d18f4u   // the options page's "controls" item (target at +4)
#define M_H2_CTL     0x40c1e0u   // handler 2: "came back from the controls page" compare, imm32
#define M_LOC_PAGE   0x4d090cu   // the location page (track, laps, ...)
#define M_ROOT_LOC   0x4d1d24u   // the main menu's "location" item (target at +4)
#define M_ID0        0x600       // our first text id (the game's run to 1,497 in every language)

struct GRec { u8 fs, a, b, c; short x, y; u32 off; };
struct GItem { u8 kind, b1; unsigned short tid; u32 target; u8 style, action; unsigned short pad; u32 value; u32 list; };
struct GPage { u32 art, bg; unsigned short handler, cur; u32 items[20]; };

// item styles (the game's): 0x01 skipped, 0x02 opens a page, 0x04 choice, 0x08 DONE, 0x10 CANCEL
enum { ST_SUB = 0x02, ST_CHOICE = 0x04, ST_DONE = 0x08, ST_CANCEL = 0x10 };

// ---- our TEXT table: our words (menu_text.h), then the numbers our value lists show ----
#define M_SLOT 40                          // bytes kept for each of our strings (room to change them in place)
#define M_NUMS 48                          // numbers ("60", "1.25", ...), made once at start-up
static u8 g_text[0x18000];
static u32 g_game_text;                    // the game's own table, freed by the game
static int g_text_ok;
static char g_num[M_NUMS][12];
static int g_nnum;
#define M_NREC (MT_COUNT + M_NUMS)
#define M_NUM_ID(k) (M_ID0 + MT_COUNT + (k))

static int g_applied;
static void gfx_target(int ours_on);
typedef int (__cdecl *setting_fn)(int id, int op, int value);
static setting_fn glide_setting(void);

static u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }

static const char *mt_string(int i, int lang)
{
    const char *const *t = (lang >= 0 && lang < 6) ? g_mt_lang[lang] : 0;
    return (t && t[i]) ? t[i] : g_mt_def[i].en;
}

static GRec *mt_rec(int i) { return (GRec *)g_text + M_ID0 + i; }

static void mt_style(GRec *r, int kind)
{
    static const u8 st[5][4] = { { 18, 5, 5, 4 }, { 18, 1, 2, 4 }, { 18, 3, 4, 3 }, { 18, 1, 2, 4 }, { 18, 1, 2, 3 } };
    r->fs = st[kind][0]; r->a = st[kind][1]; r->b = st[kind][2]; r->c = st[kind][3];
}

// after the game loads TEXT.<lang> (buf = its table, 0 if the load failed): ours replaces it in the pointer
extern "C" void __cdecl ult_menu_text_loaded(u32 buf)
{
    g_game_text = buf;
    g_text_ok = 0;
    *(volatile u32 *)M_TEXT_PTR = buf;
    gfx_target(0);                         // the game's graphics page unless our text is in place
    if (!buf) return;
    const GRec *r = (const GRec *)buf;
    u32 n = r[0].off / 12, end = n * 12, i;
    if (n < 2 || n > M_ID0) { ult_log("menu: TEXT has %u records; our pages left out", n); return; }
    for (i = 0; i < n; i++) {
        u32 o = r[i].off;
        while (((const u8 *)buf)[o]) o++;
        if (o + 1 > end) end = o + 1;
    }
    u32 nrec = M_ID0 + M_NREC, shift = nrec * 12 - n * 12;
    u32 need = nrec * 12 + (end - n * 12) + 1 + MT_COUNT * M_SLOT + M_NUMS * 12;
    if (need > sizeof g_text) { ult_log("menu: TEXT too large (%u bytes); our pages left out", need); return; }
    GRec *w = (GRec *)g_text;
    for (i = 0; i < n; i++) { w[i] = r[i]; w[i].off += shift; }
    ult_memcpy(g_text + nrec * 12, (const u8 *)buf + n * 12, end - n * 12);
    u32 p = nrec * 12 + (end - n * 12), blank = p;
    g_text[p++] = 0;
    for (i = n; i < M_ID0; i++) { w[i] = r[n - 1]; w[i].off = blank; }
    // the location page: track info, track records, personal statistics, DONE and CANCEL one row lower in
    // our copy of the table, to make room for night under laps (these records are the location page's only)
    if (n > 0x3c) for (i = 0x38; i <= 0x3c; i++) w[i].y += 26;
    int lang = *(volatile u8 *)M_LANG;
    for (i = 0; i < MT_COUNT; i++) {
        GRec *q = mt_rec(i);
        mt_style(q, g_mt_def[i].kind);
        q->x = 0; q->y = 0; q->off = p;
        const char *s = mt_string(i, lang);
        u32 l = slen(s);
        if (l > M_SLOT - 1) l = M_SLOT - 1;
        ult_memcpy(g_text + p, s, l);
        g_text[p + l] = 0;
        p += M_SLOT;
    }
    for (i = 0; i < M_NUMS; i++) {        // numbers: value style, one record each
        GRec *q = (GRec *)g_text + M_NUM_ID(i);
        mt_style(q, MK_VALUE);
        q->x = 0; q->y = 0; q->off = p;
        ult_memcpy(g_text + p, g_num[i], 12);
        p += 12;
    }
    *(volatile u32 *)M_TEXT_PTR = (u32)g_text;
    g_text_ok = 1;
    gfx_target(glide_setting() != 0);
    ult_log("menu: TEXT merged (language %d): the game's %u records, ours %u to %u", lang, n, M_ID0, M_ID0 + M_NREC - 1);
}

// the game frees the table (and the loader frees the previous one): hand it the game's own buffer
extern "C" u32 __cdecl ult_menu_text_buf(void)
{
    u32 t = *(volatile u32 *)M_TEXT_PTR;
    return t == (u32)g_text ? g_game_text : t;
}

// ---- the settings, through nfs2glide.dll's nfs2glide_setting and nfs2input.dll's nfs2input_rumble ----
typedef int (__cdecl *rumble_fn)(int op, int value);
static setting_fn g_set;
static rumble_fn g_rumble;
static int g_set_looked;

static setting_fn glide_setting(void)
{
    if (!g_set && g_set_looked < 100) {    // looked up again until nfs2glide.dll is loaded
        g_set_looked++;
        HMODULE h = GetModuleHandleA("nfs2glide.dll");
        if (h) g_set = (setting_fn)GetProcAddress(h, "nfs2glide_setting");
        h = GetModuleHandleA("nfs2input.dll");
        if (h) g_rumble = (rumble_fn)GetProcAddress(h, "nfs2input_rumble");
    }
    return g_set;
}

#define MS_RUMBLE 100                      // ours: nfs2input.dll's rumble
static int s_call(int id, int op, int v)
{
    if (id == MS_RUMBLE) return g_rumble ? g_rumble(op, v) : 0;
    return g_set ? g_set(id, op, v) : 0;
}

// a setting shown as a choice item: every value it can take (in nfs2glide units) with its text, and the
// values offered now (the window sizes and render heights that fit this screen)
#define T_OFF 0xd8                         // the game's own "off" and "on"
#define T_ON  0xd7
#define TX(t) (M_ID0 + (t))                // one of our words as a text id
#define MAXV 12
struct MSet {
    int id, label;
    int staged;                            // 1: display, through apply and the countdown
    int nall, allv[MAXV], allt[MAXV];      // every value and its text id
    int nv, vals[MAXV];                    // offered now
    u8 idx;                                // the item's value byte: index into vals
    u8 base;                               // idx as shown on entry (the nearest step to the value in force)
    u8 touched;                            // stepped by the player since: only then is the value set or saved
    int snap;                              // the value when the page was entered
    unsigned short list[MAXV + 1];
};
static MSet g_sets[24];
static int g_nsets;
#define N(a) (int)(sizeof a / sizeof a[0])

// a text record of ours for a short string (numbers, "1280x960"), made once and shared
static int pool_text(const char *t)
{
    for (int k = 0; k < g_nnum; k++) {
        int i = 0;
        while (t[i] && g_num[k][i] == t[i]) i++;
        if (!t[i] && !g_num[k][i]) return M_NUM_ID(k);
    }
    if (g_nnum >= M_NUMS) return T_OFF;    // never: the lists fit
    for (int i = 0; i < 11 && (g_num[g_nnum][i] = t[i]) != 0; i++) ;
    g_num[g_nnum][11] = 0;
    return M_NUM_ID(g_nnum++);
}
static int put_int(char *t, int v)
{
    char b[8]; int n = 0, m = 0;
    do { b[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) t[m++] = b[--n];
    t[m] = 0;
    return m;
}
static int num_text(int v, int hundredths)
{
    char t[8];
    if (!hundredths) { put_int(t, v); return pool_text(t); }
    int n = put_int(t, v / 100);           // 0.5, 1.25, 2.0, 10.0
    t[n++] = '.';
    t[n++] = '0' + v % 100 / 10;
    if (v % 10) t[n++] = '0' + v % 10;
    t[n] = 0;
    return pool_text(t);
}

static MSet *add_set(int id, int label, int staged, int n, const int *v, const int *tx, int hundredths)
{
    MSet &m = g_sets[g_nsets++];
    m.id = id; m.label = label; m.staged = staged; m.nall = n;
    for (int k = 0; k < n; k++) {
        m.allv[k] = v[k];
        m.allt[k] = tx ? tx[k] : num_text(v[k], hundredths);
    }
    m.nv = n;
    for (int k = 0; k < n; k++) m.vals[k] = v[k];
    return &m;
}

static void list_of(MSet &m)
{
    for (int k = 0; k < m.nv; k++)
        for (int j = 0; j < m.nall; j++) if (m.allv[j] == m.vals[k]) m.list[k] = (unsigned short)m.allt[j];
    m.list[m.nv] = 0;
}

static void build_sets(void)
{
    static const int onoff[2] = { 0, 1 }, t_onoff[2] = { T_OFF, T_ON };
    static const int fps[2] = { 60, 64 }, hud[7] = { 50, 75, 100, 125, 150, 175, 200 }, aniso[5] = { 0, 2, 4, 8, 16 },
                     fov[9] = { 70, 75, 80, 85, 90, 95, 100, 105, 110 }, dd[5] = { 100, 125, 150, 175, 200 },
                     md[4] = { 100, 250, 500, 1000 }, vs[3] = { 0, 1, 2 }, rh[5] = { 0, 480, 960, 1440, 2160 },
                     ww[8] = { 640, 800, 1024, 1280, 1600, 1920, 2560, 2880 };
    int t_aniso[5], t_screen[2] = { TX(MT_V_FULL), TX(MT_V_WINDOW) }, t_vs[3] = { T_OFF, T_ON, TX(MT_V_VARIABLE) }, t_rh[5], t_ww[8];
    t_aniso[0] = T_OFF;
    for (int k = 1; k < 5; k++) t_aniso[k] = num_text(aniso[k], 0);
    t_rh[0] = TX(MT_V_NATIVE);
    for (int k = 1; k < 5; k++) t_rh[k] = num_text(rh[k], 0);
    for (int k = 0; k < 8; k++) {
        char t[12];
        int n = put_int(t, ww[k]);
        t[n++] = 'x';
        put_int(t + n, ww[k] * 3 / 4);
        t_ww[k] = pool_text(t);
    }
    add_set(MS_WINDOWED, MT_SCREEN, 1, 2, onoff, t_screen, 0);
    add_set(MS_WINDOW_W, MT_WIN_SIZE, 1, 8, ww, t_ww, 0);
    add_set(MS_WIDESCREEN, MT_WIDESCREEN, 1, 2, onoff, t_onoff, 0);
    add_set(MS_RENDER_H, MT_RENDER_H, 1, 5, rh, t_rh, 0);
    add_set(MS_VSYNC, MT_VSYNC, 1, 3, vs, t_vs, 0);
    add_set(MS_FRAME_LIMIT, MT_FRAME_LIMIT, 0, 2, fps, 0, 0);
    add_set(MS_HUD_SCALE, MT_HUD_SCALE, 0, 7, hud, 0, 1);
    add_set(MS_MIRROR_DROP, MT_MIRROR_DROP, 0, 2, onoff, t_onoff, 0);
    add_set(MS_CRT, MT_CRT, 0, 2, onoff, t_onoff, 0);
    add_set(MS_INT_SCALE, MT_INT_SCALE, 0, 2, onoff, t_onoff, 0);
    add_set(MS_ANISO, MT_ANISO, 0, 5, aniso, t_aniso, 0);
    add_set(MS_FOV, MT_FOV, 0, 9, fov, 0, 0);
    add_set(MS_DRAW_DIST, MT_DRAW_DIST, 0, 5, dd, 0, 1);
    add_set(MS_TRACK_DETAIL, MT_TRACK_DETAIL, 0, 2, onoff, t_onoff, 0);
    add_set(MS_CAR_DETAIL, MT_CAR_DETAIL, 0, 2, onoff, t_onoff, 0);
    add_set(MS_MIRROR_DETAIL, MT_MIRROR_DETAIL, 0, 2, onoff, t_onoff, 0);
    add_set(MS_MIRROR_DIST, MT_MIRROR_DIST, 0, 4, md, 0, 1);
    add_set(MS_FOG, MT_FOG, 0, 2, onoff, t_onoff, 0);
    add_set(MS_RUMBLE, MT_RUMBLE, 0, 2, onoff, t_onoff, 0);
    add_set(MS_NIGHT, MT_NIGHT, 0, 2, onoff, t_onoff, 0);
    for (int i = 0; i < g_nsets; i++) list_of(g_sets[i]);
}

// window sizes that fit the desktop with room for the title bar, render heights below the screen's own
static void fit_screen(void)
{
    int dh = s_call(0, MSO_DESKTOP_H, 0);
    for (int i = 0; i < g_nsets; i++) {
        MSet &m = g_sets[i];
        if (m.id != MS_WINDOW_W && m.id != MS_RENDER_H) continue;
        m.nv = 0;
        for (int k = 0; k < m.nall; k++) {
            int v = m.allv[k];
            if (m.id == MS_WINDOW_W ? v * 3 / 4 <= dh - 80 || k == 0 : v == 0 || v < dh) m.vals[m.nv++] = v;
        }
        list_of(m);
    }
    ult_log("menu: display page: desktop height %d", dh);
}

// the step nearest a value (a hand-edited value between steps shows as the nearest)
static u8 nearest(const MSet &m, int v)
{
    int best = 0;
    for (int k = 1; k < m.nv; k++) {
        int d = m.vals[k] - v, b = m.vals[best] - v;
        if ((d < 0 ? -d : d) < (b < 0 ? -b : b)) best = k;
    }
    return (u8)best;
}

// ---- pages ----
enum { MA_APPLY = 0x19 };                  // our action ids (the game's switch ends at 0x18)
static GItem g_items[64];
static int g_nitems;
static GPage g_gfx, g_display, g_picture, g_world, g_controls, g_keep, g_location;
static GPage *const g_ours[] = { &g_gfx, &g_display, &g_picture, &g_world, &g_controls, &g_keep, &g_location };
static const GPage *g_controls_game = (const GPage *)M_CTL_PAGE;
static GItem *g_win_size_item;

static int ours(u32 page)
{
    for (u32 i = 0; i < sizeof g_ours / sizeof g_ours[0]; i++) if (page == (u32)g_ours[i]) return 1;
    return 0;
}

static GItem *new_item(const GItem &like, int text)
{
    GItem *it = &g_items[g_nitems++];
    *it = like;
    it->tid = (unsigned short)(M_ID0 + text);
    return it;
}

static MSet *set_of(const GItem *it)
{
    for (int i = 0; i < g_nsets; i++) if (it->value == (u32)&g_sets[i].idx) return &g_sets[i];
    return 0;
}
static MSet *set_id(int id)
{
    for (int i = 0; i < g_nsets; i++) if (g_sets[i].id == id) return &g_sets[i];
    return 0;
}

static void place(int text, int x, int y) { GRec *r = mt_rec(text); r->x = (short)x; r->y = (short)y; }

// labels are placed when a page is entered: rows 26 apart, the two buttons 43 below the last row (as the
// game's own option pages), the title at y 105; labels end at x 426 (416 on the controls page)
static void layout(u32 page)
{
    if (!g_text_ok) return;
    if (page == (u32)&g_location) { place(MT_NIGHT, 376, 159); return; }   // under laps, where track info was
    const GPage *p = (const GPage *)page;
    int row = 0, x = 426, y0 = 144, dx = -1, cx = -1;
    if (page == (u32)&g_gfx) row = 5;              // after the game's five rows
    if (page == (u32)&g_controls) { x = 416; y0 = 170; row = 3; }   // after setup, steering, force feedback
    for (int i = 0; i < 20 && p->items[i]; i++) {
        const GItem *it = (const GItem *)p->items[i];
        int t = it->tid - M_ID0;
        if (t < 0 || t >= MT_COUNT) continue;
        switch (g_mt_def[t].kind) {
        case MK_TITLE: place(t, x, 105); break;
        case MK_LABEL: place(t, x, y0 + 26 * row++); break;
        case MK_DONE: dx = t; break;
        case MK_CANCEL: cx = t; break;
        }
    }
    int dy = row ? y0 + 26 * (row - 1) + 43 : y0;
    if (dx >= 0) place(dx, x, dy);
    if (cx >= 0) place(cx, x + 40, dy);
}

// the window size is offered in a window only (shown dimmed in full screen, as the game dims an item that
// does not apply)
static void dim_window_size(void)
{
    MSet *s = set_id(MS_WINDOWED);
    if (g_win_size_item && s) g_win_size_item->style = (u8)(ST_CHOICE | (s->vals[s->idx] ? 0 : 0x01));
}

// ---- apply and the countdown ----
#define KEEP_SECONDS 15
static int g_old[MS_COUNT], g_applied_n, g_count = -1, g_back_from_keep;
static DWORD g_count_t;

static void countdown_text(void)
{
    if (!g_text_ok) return;
    char *s = (char *)g_text + mt_rec(MT_COUNTDOWN)->off;
    const char *t = mt_string(MT_COUNTDOWN, *(volatile u8 *)M_LANG);
    int n = 0;
    for (int i = 0; t[i] && n < M_SLOT - 4; i++) {
        if (t[i] == '%' && t[i + 1] == 'd') { n += put_int(s + n, g_count < 0 ? 0 : g_count); i++; }
        else s[n++] = t[i];
    }
    s[n] = 0;
}

extern "C" void ult_menu_message(void);
extern "C" { u32 g_menu_msgbox = 0x402cd0u; }

// a value typed by hand between steps shows as the nearest step; it is set or saved only once the
// player steps that item (touched), so entering a page and leaving with DONE changes nothing
static void mark_touched(MSet &m) { if (m.idx != m.base) m.touched = 1; }
static void set_base(MSet &m, u8 idx) { m.idx = m.base = idx; m.touched = 0; }
static int staged_pending(void)
{
    for (int i = 0; i < g_nsets; i++) {
        MSet &m = g_sets[i];
        mark_touched(m);
        if (m.staged && m.touched && m.vals[m.idx] != s_call(m.id, MSO_GET, 0)) return 1;
    }
    return 0;
}

// apply: every staged value set in nfs2glide.dll; if one is refused, all go back at once with the game's
// message box; otherwise the countdown page
static u32 apply(void)
{
    g_applied_n = 0;
    for (int i = 0; i < g_nsets; i++) if (g_sets[i].staged) g_old[g_sets[i].id] = s_call(g_sets[i].id, MSO_GET, 0);
    for (int i = 0; i < g_nsets; i++) {
        MSet &m = g_sets[i];
        if (!m.staged) continue;
        mark_touched(m);
        if (!m.touched) continue;
        int now = g_old[m.id], want = m.vals[m.idx];
        if (want == now) continue;
        int got = s_call(m.id, MSO_SET, want);
        g_applied_n++;
        if (got != want) {
            ult_log("menu: apply: %d refused; every display setting put back", m.id);
            for (int j = 0; j < g_nsets; j++) if (g_sets[j].staged) {
                s_call(g_sets[j].id, MSO_SET, g_old[g_sets[j].id]);
                set_base(g_sets[j], nearest(g_sets[j], g_old[g_sets[j].id]));
            }
            dim_window_size();
            __asm__ volatile ("pushal\n\tmovl %0, %%eax\n\tcall *%1\n\tpopal" :: "r"(M_ID0 + MT_FAILED), "m"(g_menu_msgbox) : "memory");
            g_applied_n = 0;
            return 0;
        }
    }
    if (!g_applied_n) return 0;
    g_count = KEEP_SECONDS; g_count_t = GetTickCount();
    countdown_text();
    ult_log("menu: apply: %d display setting%s changed; keep them? (%d seconds)", g_applied_n, g_applied_n == 1 ? "" : "s", KEEP_SECONDS);
    return (u32)&g_keep;
}

// the page engine calls a page's handler: once for each visit of the page
extern "C" void __cdecl ult_menu_page_enter(u32 page)
{
    if (!ours(page)) return;
    const GPage *p = (const GPage *)page;
    if (page == (u32)&g_display) fit_screen();
    for (int i = 0; i < 20 && p->items[i]; i++) {   // our settings as they are now
        MSet *m = set_of((const GItem *)p->items[i]);
        if (!m) continue;
        if (g_back_from_keep && !m->staged) continue;   // back from the countdown: the others keep their first values
        m->snap = s_call(m->id, MSO_GET, 0);
        set_base(*m, nearest(*m, m->snap));
        ult_log("menu: setting %d is %d (step %d of %d)", m->id, m->snap, m->idx, m->nv);
    }
    g_back_from_keep = 0;
    if (page == (u32)&g_display) dim_window_size();
    if (page == (u32)&g_keep) g_keep.cur = 1;   // revert: Enter by mistake changes nothing
    layout(page);
}
// leaving: CANCEL or Esc (-2) puts our settings back; DONE (-1) saves the ones changed. The countdown page:
// keep (-1) saves the display settings applied, revert, Esc or the time running out (-2) puts them back.
extern "C" u32 __cdecl ult_menu_page_leave(u32 page, u32 code)
{
    if (!ours(page)) return code;
    if (page == (u32)&g_keep) {
        int kept = code == 0xffffffffu;
        for (int i = 0; i < g_nsets; i++) {
            MSet &m = g_sets[i];
            if (!m.staged || s_call(m.id, MSO_GET, 0) == g_old[m.id]) continue;
            if (kept) s_call(m.id, MSO_SAVE, 0);
            else s_call(m.id, MSO_SET, g_old[m.id]);
        }
        ult_log("menu: display settings %s", kept ? "kept and saved" : "put back");
        g_count = -1;
        g_back_from_keep = 1;
        return code;
    }
    const GPage *p = (const GPage *)page;
    int put = 0, saved = 0;
    for (int i = 0; i < 20 && p->items[i]; i++) {
        MSet *m = set_of((const GItem *)p->items[i]);
        if (!m || m->staged) continue;     // display settings are saved on keep only
        // pages with the game's own handler (the location page) step our byte without passing our key hook:
        // the value is taken from the byte here
        mark_touched(*m);
        if (m->touched && m->idx < m->nv && m->vals[m->idx] != s_call(m->id, MSO_GET, 0)) s_call(m->id, MSO_SET, m->vals[m->idx]);
        int now = s_call(m->id, MSO_GET, 0);
        if (now == m->snap) continue;
        if (code == 0xfffffffeu) { s_call(m->id, MSO_SET, m->snap); put++; }
        else if (code == 0xffffffffu) saved += s_call(m->id, MSO_SAVE, 0) != 0;
    }
    if (put) ult_log("menu: CANCEL, %d setting%s put back", put, put == 1 ? "" : "s");
    if (saved) ult_log("menu: DONE, %d setting%s saved to nfs2glide.ini", saved, saved == 1 ? "" : "s");
    return code;
}
// handler 0 passed a key to the item code: a setting whose value byte changed is applied at once (display
// settings wait for apply); apply, and DONE with display settings not yet applied, go to the countdown
// debug: where the menu loop's time goes (handler 0's key read, with the stick read inside it, and the
// item code), logged once a minute while menus are up; GetTickCount only (in Windows 98's kernel32), so
// single reads are coarse but the sums over a minute are fair
extern "C" void __cdecl ult_mt_begin(void);
extern "C" void __cdecl ult_mt_end(int what);
#ifdef ULT_DEBUG
static DWORD g_mt_t0[3], g_mt_sum[3], g_mt_max[3], g_mt_n[3], g_mt_ours, g_mt_start;
extern "C" void __cdecl ult_mt_begin3(int what) { g_mt_t0[what] = GetTickCount(); }
extern "C" void __cdecl ult_mt_begin(void) { ult_mt_begin3(0); }
extern "C" void __cdecl ult_mt_end(int what)
{
    DWORD now = GetTickCount(), d = now - g_mt_t0[what];
    g_mt_sum[what] += d; g_mt_n[what]++;
    if (d > g_mt_max[what]) g_mt_max[what] = d;
    if (what != 0) return;
    if (!g_mt_start) g_mt_start = now;
    if (now - g_mt_start < 60000) return;
    ult_log("menu timing, last %lu s: %lu turns of the menu loop (%lu on our pages); key read %lu ms (max %lu), the stick inside it %lu ms in %lu reads (max %lu), item code %lu ms (max %lu)",
            (now - g_mt_start) / 1000, g_mt_n[0], g_mt_ours, g_mt_sum[0], g_mt_max[0], g_mt_sum[2], g_mt_n[2], g_mt_max[2],
            g_mt_sum[1], g_mt_max[1]);
    for (int i = 0; i < 3; i++) g_mt_sum[i] = g_mt_max[i] = g_mt_n[i] = 0;
    g_mt_ours = 0; g_mt_start = now;
}
#define MT_OURS(page) (ours(page) ? (void)g_mt_ours++ : (void)0)
#else
extern "C" void __cdecl ult_mt_begin3(int) {}
extern "C" void __cdecl ult_mt_begin(void) {}
extern "C" void __cdecl ult_mt_end(int) {}
#define MT_OURS(page) ((void)0)
#endif

static int g_tick_x = -1, g_tick_y;
extern "C" u32 __cdecl ult_menu_key(u32 page, u32 key, u32 res)
{
    if (page == (u32)&g_keep && g_tick_x >= 0 && (key & 0xffff) == 1) {
        int x = g_tick_x, y = g_tick_y;
        g_tick_x = -1;
        g_keep.cur = 100;
        *(volatile int *)0x4d2a90u = x; *(volatile int *)0x4d2a94u = y;
        __asm__ volatile ("call *%2" : "+a"(x), "+d"(y) : "r"(0x4208b0u) : "ecx", "memory", "cc");   // the pointer set
    }
    if (!ours(page) || page == (u32)&g_keep) return res;
    const GPage *p = (const GPage *)page;
    for (int i = 0; i < 20 && p->items[i]; i++) {
        MSet *m = set_of((const GItem *)p->items[i]);
        if (!m) continue;
        mark_touched(*m);
        if (m->staged || !m->touched || m->idx >= m->nv) continue;
        int want = m->vals[m->idx], now = s_call(m->id, MSO_GET, 0);
        if (want == now) continue;
        int got = s_call(m->id, MSO_SET, want);
        if (got != want) set_base(*m, nearest(*m, got));   // refused: the value in force shown
    }
    if (page != (u32)&g_display) return res;
    dim_window_size();
    const GItem *cur = p->cur < 20 ? (const GItem *)p->items[p->cur] : 0;
    if ((key & 0xffff) == 0x0d && cur && cur->action == MA_APPLY) { u32 k = apply(); return k ? k : res; }
    if (res == 0xffffffffu && staged_pending()) { u32 k = apply(); if (k) return k; }
    if (res == 0xfffffffeu) for (int i = 0; i < g_nsets; i++) if (g_sets[i].staged) set_base(g_sets[i], nearest(g_sets[i], s_call(g_sets[i].id, MSO_GET, 0)));
    return res;
}
// handler 0 read a menu key (0 if none): on the countdown page, a tick once a second (key 1, which the item
// code ignores, so the page is drawn again with the new number), and Esc when the time runs out
extern "C" u32 __cdecl ult_menu_read_key(u32 key, u32 page)
{
    MT_OURS(page);
    if (page != (u32)&g_keep || g_count < 0 || (key & 0xffff)) return key;
    if (GetTickCount() - g_count_t < 1000) return key;
    g_count_t += 1000;
    if (--g_count < 0) { ult_log("menu: no answer in %d seconds: display settings put back", KEEP_SECONDS); return 0x1b; }
    countdown_text();
    // with no item under the pointer (cur 100), the item code would take the last item back and put the
    // pointer on it: noted here and undone after it (ult_menu_key), so the pointer stays where the mouse left it
    g_tick_x = g_keep.cur == 100 ? *(volatile int *)0x4d2a90u : -1;
    g_tick_y = *(volatile int *)0x4d2a94u;
    return 1;
}

#ifdef ULT_DEBUG
#define MT_ASM(x) x                        // the menu loop timing calls (debug build only)
#else
#define MT_ASM(x)
#endif
extern "C" { u32 g_menu_item_code = M_ITEM_CODE, g_menu_read_key = M_READ_KEY, g_warp_lo, g_warp_hi; }
extern "C" void ult_menu_text_entry(void), ult_menu_free_edx(void), ult_menu_free_ecx(void), ult_menu_engine_entry(void),
    ult_menu_key_entry(void), ult_menu_readkey_entry(void), ult_menu_warp_entry(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_menu_text_entry\n"
    "_ult_menu_text_entry:\n"              // replaces "mov [0x4d29cc], eax"
    "    pushad\n    push eax\n    call _ult_menu_text_loaded\n    add esp, 4\n    popad\n    ret\n"
    ".globl _ult_menu_free_edx\n"
    "_ult_menu_free_edx:\n"                // replaces "mov edx, [0x4d29cc]"
    "    push eax\n    push ecx\n    call _ult_menu_text_buf\n    mov edx, eax\n    pop ecx\n    pop eax\n    ret\n"
    ".globl _ult_menu_free_ecx\n"
    "_ult_menu_free_ecx:\n"                // replaces "mov ecx, [0x4d29cc]"
    "    push eax\n    push edx\n    call _ult_menu_text_buf\n    mov ecx, eax\n    pop edx\n    pop eax\n    ret\n"
    ".globl _ult_menu_engine_entry\n"
    "_ult_menu_engine_entry:\n"            // replaces "call [edx*4 + 0x4d1fac]" (eax = ebx = the page)
    "    pushad\n    push ebx\n    call _ult_menu_page_enter\n    add esp, 4\n    popad\n"
    "    call dword ptr [edx*4 + 0x4d1fac]\n"
    "    pushad\n    push eax\n    push ebx\n    call _ult_menu_page_leave\n    add esp, 8\n"
    "    mov dword ptr [esp + 28], eax\n    popad\n    ret\n"
    ".globl _ult_menu_key_entry\n"
    "_ult_menu_key_entry:\n"               // replaces "call 0x410414" in handler 0 (eax = page, edx = key)
    MT_ASM("    pushad\n    push 1\n    call _ult_mt_begin3\n    add esp, 4\n    popad\n")
    "    push edx\n    push eax\n"
    "    call dword ptr [_g_menu_item_code]\n"
    MT_ASM("    pushad\n    push 1\n    call _ult_mt_end\n    add esp, 4\n    popad\n")
    "    pushad\n    push eax\n    push dword ptr [esp + 40]\n    push dword ptr [esp + 40]\n    call _ult_menu_key\n    add esp, 12\n"
    "    mov dword ptr [esp + 28], eax\n    popad\n    add esp, 8\n    ret\n"
    ".globl _ult_menu_readkey_entry\n"
    "_ult_menu_readkey_entry:\n"           // replaces "call 0x405950" in handler 0 (esi = page)
    MT_ASM("    pushad\n    call _ult_mt_begin\n    popad\n")
    "    call dword ptr [_g_menu_read_key]\n"
    MT_ASM("    pushad\n    push 0\n    call _ult_mt_end\n    add esp, 4\n    popad\n")
    "    pushad\n    push esi\n    push eax\n    call _ult_menu_read_key\n    add esp, 8\n"
    "    mov dword ptr [esp + 28], eax\n    popad\n    ret\n"
    // the pointer put on an item by a key (0x422350): a CANCEL item's place is its text's x + 3 + 46,
    // inside the game's long "CANCEL" but past a short word of ours ("revert"), where the hover test then
    // finds no item and Enter does nothing. Our items: x + 6, inside the word
    ".globl _ult_menu_warp_entry\n"
    "_ult_menu_warp_entry:\n"             // replaces "add dword ptr [0x4d2a90], 0x2e" (edx = the item)
    "    cmp edx, dword ptr [_g_warp_lo]\n    jb 1f\n    cmp edx, dword ptr [_g_warp_hi]\n    jae 1f\n"
    "    add dword ptr [0x4d2a90], 3\n    ret\n"
    "1:  add dword ptr [0x4d2a90], 0x2e\n    ret\n"
    ".att_syntax\n");

static int m_write(u32 va, const u8 *b, int n)
{
    DWORD old;
    if (!VirtualProtect((void *)va, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 0; i < n; i++) ((volatile u8 *)va)[i] = b[i];
    VirtualProtect((void *)va, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, n);
    return 1;
}
static int m_same(u32 va, const u8 *b, int n)
{
    for (int i = 0; i < n; i++) if (((volatile u8 *)va)[i] != b[i]) return 0;
    return 1;
}
static int m_call(u32 va, void (*fn)(void), int len)
{
    u8 b[8] = { 0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90 };
    *(u32 *)(b + 1) = (u32)(void *)fn - (va + 5);
    return m_write(va, b, len);
}
static int m_calls(u32 va, u32 target) { return *(volatile u8 *)va == 0xe8 && va + 5 + *(volatile u32 *)(va + 1) == target; }

// the options page's "graphics" and "controls" items and handler 2's compares: our copies, or the game's
// pages while our text (or the DLL that keeps the settings) is missing, so no item of ours is ever drawn
// without its text or acts on nothing
static void retarget(u32 item, u32 cmp, u32 pg)
{
    if (*(volatile u32 *)(item + 4) == pg) return;
    m_write(cmp, (const u8 *)&pg, 4);
    m_write(item + 4, (const u8 *)&pg, 4);
}
static void gfx_target(int on)
{
    if (!g_applied) return;
    retarget(M_OPT_GFX, M_H2_GFX, on ? (u32)&g_gfx : M_GFX_PAGE);
    retarget(M_OPT_CTL, M_H2_CTL, on && g_rumble ? (u32)&g_controls : M_CTL_PAGE);
    // the location page: the main menu's item and handler 2's four compares of the page's address
    u32 lp = on ? (u32)&g_location : M_LOC_PAGE;
    if (*(volatile u32 *)(M_ROOT_LOC + 4) != lp) {
        static const u32 cmp[4] = { 0x40c53cu, 0x40c6edu, 0x40c8f8u, 0x40cdbfu };
        for (int i = 0; i < 4; i++) m_write(cmp[i], (const u8 *)&lp, 4);
        m_write(M_ROOT_LOC + 4, (const u8 *)&lp, 4);
    }
}

// ---- night for replays: a side file next to each saved replay (nfs2glide.dll writes and reads it) ----
extern int g_rpy_night;                    // night.cpp: the replay in replay.rpy is of a night race
typedef int (__cdecl *replay_fn)(int op, const char *rpy, int night);
static replay_fn g_rn;
static replay_fn replay_night(void)
{
    if (!g_rn) { HMODULE h = GetModuleHandleA("nfs2glide.dll"); if (h) g_rn = (replay_fn)GetProcAddress(h, "nfs2glide_replay_night"); }
    return g_rn;
}
extern "C" void __cdecl ult_menu_replay_saved(const char *path)
{
    if (replay_night()) g_rn(1, path, g_rpy_night);
}
extern "C" void __cdecl ult_menu_replay_view(const char *path)
{
    if (!path || !path[0]) return;         // the last race's replay: its own night state
    g_rpy_night = replay_night() ? g_rn(0, path, 0) : 0;
    ult_log("menu: replay %s: %s", path, g_rpy_night ? "night" : "day");
}
extern "C" void __cdecl ult_menu_replay_deleted(const char *path)
{
    if (replay_night()) g_rn(2, path, 0);
}
// the location page's night setting, for night.cpp at race load (0 without the menu)
extern "C" int ult_menu_night(void)
{
    return g_applied && g_set ? s_call(MS_NIGHT, MSO_GET, 0) : 0;
}

extern "C" { u32 g_k409b80 = 0x409b80u, g_k409b20 = 0x409b20u, g_k485e1e = 0x485e1eu, g_rpath; }
extern "C" void ult_menu_rsave_entry(void), ult_menu_rview_entry(void), ult_menu_rdel_entry(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_menu_rsave_entry\n"
    "_ult_menu_rsave_entry:\n"            // replaces "call 0x409b80" (save replay.rpy as eax)
    "    mov dword ptr [_g_rpath], eax\n    call dword ptr [_g_k409b80]\n"
    "    pushad\n    push dword ptr [_g_rpath]\n    call _ult_menu_replay_saved\n    add esp, 4\n    popad\n    ret\n"
    ".globl _ult_menu_rview_entry\n"
    "_ult_menu_rview_entry:\n"            // replaces "call 0x409b20" (view the replay eax; empty: the last race's)
    "    pushad\n    push eax\n    call _ult_menu_replay_view\n    add esp, 4\n    popad\n    jmp dword ptr [_g_k409b20]\n"
    ".globl _ult_menu_rdel_entry\n"
    "_ult_menu_rdel_entry:\n"             // replaces "call 0x485e1e" in delete replay (eax = the file)
    "    mov dword ptr [_g_rpath], eax\n    call dword ptr [_g_k485e1e]\n"
    "    pushad\n    push dword ptr [_g_rpath]\n    call _ult_menu_replay_deleted\n    add esp, 4\n    popad\n    ret\n"
    ".att_syntax\n");

static GItem *setting_item(const GItem &choice_like, int id)
{
    for (int i = 0; i < g_nsets; i++) {
        if (g_sets[i].id != id) continue;
        GItem *it = new_item(choice_like, g_sets[i].label);
        it->style = ST_CHOICE; it->action = 0; it->target = 0;
        it->value = (u32)&g_sets[i].idx; it->list = (u32)g_sets[i].list;
        return it;
    }
    return 0;
}

// a new page (handler 0): its settings, DONE, CANCEL, the title
static void sub_page(GPage *p, int title, const GPage *like, const int *ids, int nids)
{
    p->art = like->art; p->bg = like->bg; p->handler = 0; p->cur = 0;
    const GItem *choice = (const GItem *)like->items[0], *done = (const GItem *)like->items[5],
                *cancel = (const GItem *)like->items[6], *ttl = (const GItem *)like->items[7];
    int n = 0;
    for (int i = 0; i < nids; i++) {
        if (ids[i] == -1) {                // apply
            GItem *a = new_item(*(const GItem *)like->items[4], MT_APPLY);
            a->style = 0; a->action = MA_APPLY; a->target = 0;
            p->items[n++] = (u32)a;
            continue;
        }
        GItem *it = setting_item(*choice, ids[i]);
        if (ids[i] == MS_WINDOW_W) g_win_size_item = it;
        p->items[n++] = (u32)it;
    }
    p->items[n++] = (u32)new_item(*done, MT_DONE);
    p->items[n++] = (u32)new_item(*cancel, MT_CANCEL);
    p->items[n++] = (u32)new_item(*ttl, title);
    p->items[n] = 0;
}

// Windows NT, supported exe (from ult_compat_apply)
int ult_menu_apply(void)
{
    static const u8 o_set[5] = { 0xa3, 0xcc, 0x29, 0x4d, 0x00 }, o_lfree[6] = { 0x8b, 0x0d, 0xcc, 0x29, 0x4d, 0x00 },
                    o_free[6] = { 0x8b, 0x15, 0xcc, 0x29, 0x4d, 0x00 }, o_eng[7] = { 0xff, 0x14, 0x95, 0xac, 0x1f, 0x4d, 0x00 },
                    o_h2[6] = { 0x81, 0xfd, 0xc4, 0x17, 0x4d, 0x00 }, o_h2c[6] = { 0x81, 0xfd, 0xb4, 0x16, 0x4d, 0x00 };
    const GPage *gp = (const GPage *)M_GFX_PAGE, *cp = g_controls_game;
    int ok = m_same(M_LOAD_SET, o_set, 5) && m_same(M_LOAD_FREE, o_lfree, 6) && m_same(M_FREE_READ, o_free, 6)
             && m_same(M_ENGINE, o_eng, 7) && m_same(M_H2_GFX - 2, o_h2, 6) && m_same(M_H2_CTL - 2, o_h2c, 6)
             && m_calls(M_H0_ITEMS, M_ITEM_CODE) && m_calls(M_H0_KEY, M_READ_KEY)
             && *(volatile u32 *)(M_OPT_GFX + 4) == M_GFX_PAGE && *(volatile u32 *)(M_OPT_CTL + 4) == M_CTL_PAGE
             && gp->handler == 0 && cp->handler == 0
             && *(volatile u32 *)(M_ROOT_LOC + 4) == M_LOC_PAGE && ((const GPage *)M_LOC_PAGE)->handler == 2
             && *(volatile u32 *)0x40c53cu == M_LOC_PAGE && *(volatile u32 *)0x40c6edu == M_LOC_PAGE
             && *(volatile u32 *)0x40c8f8u == M_LOC_PAGE && *(volatile u32 *)0x40cdbfu == M_LOC_PAGE
             && m_calls(0x409977u, 0x409b80u) && m_calls(0x4097cbu, 0x409b20u) && m_calls(0x40986du, 0x485e1eu);
    // the graphics page as read: five items, DONE, CANCEL, the title; the controls page: three items, DONE, the title
    for (int i = 0; ok && i < 8; i++) ok = gp->items[i] != 0;
    for (int i = 0; ok && i < 5; i++) ok = cp->items[i] != 0;
    ok = ok && gp->items[8] == 0 && ((const GItem *)gp->items[5])->style == ST_DONE && ((const GItem *)gp->items[6])->style == ST_CANCEL
         && ((const GItem *)gp->items[7])->kind == 0 && ((const GItem *)gp->items[0])->style == ST_CHOICE
         && cp->items[5] == 0 && ((const GItem *)cp->items[3])->target == 0xffffffffu && ((const GItem *)cp->items[4])->kind == 0;
    if (!ok) { ult_log("menu: front end not as expected; options menu not added"); return 0; }
    build_sets();

    static const int ids_display[] = { MS_WINDOWED, MS_WINDOW_W, MS_WIDESCREEN, MS_RENDER_H, MS_VSYNC, -1,
                                       MS_FRAME_LIMIT, MS_HUD_SCALE, MS_MIRROR_DROP },
                     ids_picture[] = { MS_CRT, MS_INT_SCALE, MS_ANISO, MS_FOV },
                     ids_world[] = { MS_DRAW_DIST, MS_TRACK_DETAIL, MS_CAR_DETAIL, MS_MIRROR_DETAIL, MS_MIRROR_DIST, MS_FOG };
    sub_page(&g_display, MT_T_DISPLAY, gp, ids_display, N(ids_display));
    sub_page(&g_picture, MT_T_PICTURE, gp, ids_picture, N(ids_picture));
    sub_page(&g_world, MT_T_WORLD, gp, ids_world, N(ids_world));

    // the countdown page: the time left, then keep and revert side by side (the cursor starts on revert)
    g_keep.art = gp->art; g_keep.bg = gp->bg; g_keep.handler = 0; g_keep.cur = 0;
    {
        GItem *line = new_item(*(const GItem *)gp->items[7], MT_COUNTDOWN);   // a plain text item
        int k = 0;
        g_keep.items[k++] = (u32)new_item(*(const GItem *)gp->items[5], MT_KEEP);     // DONE-type: -1
        g_keep.items[k++] = (u32)new_item(*(const GItem *)gp->items[6], MT_REVERT);   // CANCEL-type: -2
        g_keep.items[k++] = (u32)line;
        g_keep.items[k++] = (u32)new_item(*(const GItem *)gp->items[7], MT_T_KEEP);
        g_keep.items[k] = 0;
    }

    // our copy of the graphics page: the game's five items, then display..., picture..., world detail...
    const GItem *reset = (const GItem *)gp->items[4];
    GItem *sub[3];
    static const int subt[3] = { MT_GFX_DISPLAY, MT_GFX_PICTURE, MT_GFX_WORLD };
    GPage *subp[3] = { &g_display, &g_picture, &g_world };
    for (int i = 0; i < 3; i++) {
        sub[i] = new_item(*reset, subt[i]);
        sub[i]->style = ST_SUB; sub[i]->action = 0; sub[i]->target = (u32)subp[i];
    }
    g_gfx.art = gp->art; g_gfx.bg = gp->bg; g_gfx.handler = gp->handler; g_gfx.cur = 0;
    int n = 0;
    for (int i = 0; i < 5; i++) g_gfx.items[n++] = gp->items[i];
    for (int i = 0; i < 3; i++) g_gfx.items[n++] = (u32)sub[i];
    g_gfx.items[n++] = (u32)new_item(*(const GItem *)gp->items[5], MT_DONE);
    g_gfx.items[n++] = (u32)new_item(*(const GItem *)gp->items[6], MT_CANCEL);
    g_gfx.items[n++] = gp->items[7];   // the game's GRAPHICS title
    g_gfx.items[n] = 0;

    // our copy of the controls page: setup, steering sensitivity, force feedback, rumble, DONE
    g_controls.art = cp->art; g_controls.bg = cp->bg; g_controls.handler = 0; g_controls.cur = 0;
    n = 0;
    for (int i = 0; i < 3; i++) g_controls.items[n++] = cp->items[i];
    g_controls.items[n++] = (u32)setting_item(*(const GItem *)gp->items[0], MS_RUMBLE);
    g_controls.items[n++] = (u32)new_item(*(const GItem *)cp->items[3], MT_DONE);
    g_controls.items[n++] = cp->items[4];   // the game's CONTROLS title
    g_controls.items[n] = 0;

    // our copy of the location page: track, laps, night, then the game's other items (the game's own item
    // structures, which it changes by address, e.g. in knockout races)
    {
        const GPage *lp = (const GPage *)M_LOC_PAGE;
        g_location.art = lp->art; g_location.bg = lp->bg; g_location.handler = lp->handler; g_location.cur = 0;
        int k = 0, i = 0;
        for (; i < 2; i++) g_location.items[k++] = lp->items[i];
        GItem *night = setting_item(*(const GItem *)lp->items[1], MS_NIGHT);
        g_location.items[k++] = (u32)night;
        for (; i < 18 && lp->items[i]; i++) g_location.items[k++] = lp->items[i];
        g_location.items[k] = 0;
    }

    int w = m_call(M_LOAD_SET, ult_menu_text_entry, 5) + m_call(M_LOAD_FREE, ult_menu_free_ecx, 6)
            + m_call(M_FREE_READ, ult_menu_free_edx, 6) + m_call(M_ENGINE, ult_menu_engine_entry, 7)
            + m_call(M_H0_ITEMS, ult_menu_key_entry, 5) + m_call(M_H0_KEY, ult_menu_readkey_entry, 5)
            + m_call(0x409977u, ult_menu_rsave_entry, 5) + m_call(0x4097cbu, ult_menu_rview_entry, 5)
            + m_call(0x40986du, ult_menu_rdel_entry, 5);
    g_applied = w == 9;
    {   // 0x4223b3: test byte [edx + 8], 0x10; je 0x422361; add dword ptr [0x4d2a90], 0x2e
        static const u8 warp[13] = { 0xf6, 0x42, 0x08, 0x10, 0x74, 0xa8, 0x83, 0x05, 0x90, 0x2a, 0x4d, 0x00, 0x2e };
        g_warp_lo = (u32)&g_items[0]; g_warp_hi = (u32)&g_items[64];
        if (!g_applied || !m_same(0x4223b3u, warp, 13) || !m_call(0x4223b9u, ult_menu_warp_entry, 7))
            ult_log("menu: pointer placing for our CANCEL items not as expected; left as it was");
    }
    ult_log("menu: %d of 9 sites written; graphics, controls and location pages ours once our text is loaded (%d value texts)", w, g_nnum);
    return w;
}
