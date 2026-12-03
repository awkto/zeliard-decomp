/* menu_sdl.c -- the in-game menu's drawing and input (issue #139 step 1); see menu_sdl.h. */
#include "menu_sdl.h"
#if defined(HAVE_SDL) && !defined(__EMSCRIPTEN__)     /* the web page keeps its HTML settings panel */
#include "menufont.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

typedef struct { Uint8 r, g, b; } Rgb;
/* the shipped apps' palette (zeliard-wasm's page, TouchOverlayView.kt) */
static const Rgb NAVY = { 0x08, 0x10, 0x20 }, BTN = { 0x18, 0x30, 0x4f }, EDGE = { 0x2a, 0x3f, 0x63 },
                 GOLD = { 0xe8, 0xb8, 0x4b }, CRIMSON = { 0xd6, 0x45, 0x3f }, TEAL = { 0x54, 0xc8, 0xe0 },
                 GREEN = { 0x6e, 0xe0, 0xa0 }, GREEN_BG = { 0x14, 0x3a, 0x2f }, TEXT = { 0xe6, 0xec, 0xf5 },
                 DIM = { 0x7d, 0x8a, 0xa3 }, OFF = { 0x5a, 0x6a, 0x85 }, DEEP = { 0x0f, 0x20, 0x38 },
                 SOFT = { 0xa9, 0xb4, 0xc8 },       /* #149: the legend's running text, between DIM and TEXT */
                 /* #163: the quick squares: save warm (gold on brown), load cool (teal on deep teal), an
                  * armed save red (light red on dark red, the countdown bar in CRIMSON) */
                 WARM_BG = { 0x3d, 0x2a, 0x12 }, COOL_BG = { 0x0c, 0x33, 0x3d },
                 WARM_EDGE = { 0x7a, 0x5a, 0x24 }, COOL_EDGE = { 0x22, 0x68, 0x78 },
                 ARM_BG = { 0x52, 0x14, 0x14 }, ARM_TXT = { 0xff, 0xc4, 0xb8 };

void menu_ui_init(MenuUI *u, int layout)
{
    memset(u, 0, sizeof *u);
    u->layout = layout;
    menu_init(&u->m, layout == MENU_LAYOUT_MOBILE ? MENU_SHOW_MOBILE : MENU_SHOW_DESKTOP);
}
int  menu_ui_open(const MenuUI *u) { return u->m.open; }
/* #163: a parked menu reopens with its scroll exactly as it was (keep_top), a fresh one shows its cursor */
void menu_ui_show(MenuUI *u, const MenuHost *h)
{
    int back = u->m.parked;
    menu_open(&u->m, h);
    u->fdown = u->mdrag = u->mout = 0;
    u->keep_top = back;
}
void menu_ui_show_page(MenuUI *u, const MenuHost *h, int page)
{
    menu_open_page(&u->m, h, page);
    u->fdown = u->mdrag = u->mout = 0;
    u->keep_top = 0;
}
void menu_ui_hide(MenuUI *u) { menu_park(&u->m); u->fdown = u->mdrag = u->mout = 0; }
void menu_ui_shutdown(MenuUI *u) { if (u->font) SDL_DestroyTexture(u->font); u->font = NULL; u->font_ren = NULL; }

/* ------------------------------------------------------------ primitives */
static void col(SDL_Renderer *r, Rgb c, int a) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, (Uint8)a); }
static void fill(SDL_Renderer *r, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    SDL_Rect q = { x, y, w, h };
    SDL_RenderFillRect(r, &q);
}
/* a filled rectangle with corners of radius rad, as one-pixel spans */
static void rrect(SDL_Renderer *r, int x, int y, int w, int h, int rad)
{
    if (rad * 2 > h) rad = h / 2;
    if (rad * 2 > w) rad = w / 2;
    for (int dy = 0; dy < h; dy++) {
        int inset = 0;
        int ry = dy < rad ? rad - dy : dy >= h - rad ? dy - (h - rad - 1) : 0;
        if (ry > 0) {
            int ox = 0;
            while ((ox + 1) * (ox + 1) + ry * ry <= rad * rad) ox++;
            inset = rad - ox;
        }
        fill(r, x + inset, y + dy, w - 2 * inset, 1);
    }
}
/* a rounded box with a border of width bw: the border colour, then the fill inside */
static void box(SDL_Renderer *r, int x, int y, int w, int h, int rad, int bw, Rgb border, int ba, Rgb in, int ia)
{
    if (bw > 0) { col(r, border, ba); rrect(r, x, y, w, h, rad); }
    col(r, in, ia);
    rrect(r, x + bw, y + bw, w - 2 * bw, h - 2 * bw, rad > bw ? rad - bw : 0);
}
static void disc(SDL_Renderer *r, int cx, int cy, int rad)
{
    for (int dy = -rad; dy <= rad; dy++) {
        int ox = 0;
        while ((ox + 1) * (ox + 1) + dy * dy <= rad * rad) ox++;
        fill(r, cx - ox, cy + dy, 2 * ox + 1, 1);
    }
}
/* a solid triangle pointing left (dir < 0) or right, centred on (cx, cy), half-height hh */
static void tri(SDL_Renderer *r, int cx, int cy, int hh, int dir)
{
    int w = hh;                                       /* width = half the height: a 60-ish degree arrow head */
    for (int dy = -hh; dy <= hh; dy++) {
        int len = w * (hh - (dy < 0 ? -dy : dy)) / (hh ? hh : 1);
        if (dir < 0) fill(r, cx + w / 2 - len, cy + dy, len + 1, 1);     /* the tip on the left */
        else fill(r, cx - w / 2, cy + dy, len + 1, 1);
    }
}

/* #163: a filled polygon (even-odd, a scanline at a time): n points (x, y) in units of `k` pixels
 * about (cx, cy) */
static void poly(SDL_Renderer *r, const float *P, int n, int cx, int cy, float k)
{
    float y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) { float y = P[2 * i + 1] * k; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++) {
        float yy = y + 0.5f, xs[16];
        int m = 0;
        for (int i = 0; i < n && m < 16; i++) {
            float ax = P[2 * i] * k, ay = P[2 * i + 1] * k, bx = P[2 * ((i + 1) % n)] * k, by = P[2 * ((i + 1) % n) + 1] * k;
            if ((ay <= yy) == (by <= yy)) continue;
            xs[m++] = ax + (bx - ax) * (yy - ay) / (by - ay);
        }
        for (int i = 1; i < m; i++) for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
        for (int i = 0; i + 1 < m; i += 2) {
            int xa = (int)lroundf(xs[i]), xb = (int)lroundf(xs[i + 1]);
            fill(r, cx + xa, cy + y, xb - xa, 1);
        }
    }
}

/* #163: quick save: an arrow pointing down into a tray.  (cx, cy) the middle, s the half-size */
static void icon_save(SDL_Renderer *r, int cx, int cy, int s)
{
    static const float ARROW[] = { -0.17f, -1.0f, 0.17f, -1.0f, 0.17f, -0.18f, 0.52f, -0.18f, 0.0f, 0.40f, -0.52f, -0.18f, -0.17f, -0.18f };
    static const float TRAY[] = { -0.92f, 0.12f, -0.72f, 0.12f, -0.72f, 0.72f, 0.72f, 0.72f, 0.72f, 0.12f, 0.92f, 0.12f, 0.92f, 0.92f, -0.92f, 0.92f };
    poly(r, ARROW, 7, cx, cy, (float)s);
    poly(r, TRAY, 8, cx, cy, (float)s);
}

/* #163: quick load: a circular "restore" arrow running anticlockwise (back in time).  A ring
 * (radius 0.7 s, a quarter of s thick) open at the top, its head at the top right pointing left */
static void icon_load(SDL_Renderer *r, int cx, int cy, int s)
{
    const float R = 0.70f * s, t = 0.25f * s, ro = R + t / 2, ri = R - t / 2;
    const float PI = 3.14159265f, gap0 = 60.0f, gap1 = 125.0f;      /* the opening, degrees (0 = right, anticlockwise) */
    int lim = (int)ceilf(ro);
    for (int y = -lim; y <= lim; y++) {
        int run = 0, on = 0;
        for (int x = -lim; x <= lim + 1; x++) {
            int in = 0;
            if (x <= lim) {
                float fx = x + 0.5f, fy = y + 0.5f, d2 = fx * fx + fy * fy;
                if (d2 <= ro * ro && d2 >= ri * ri) {
                    float a = atan2f(-fy, fx) * 180.0f / PI;
                    if (a < 0) a += 360.0f;
                    in = !(a > gap0 && a < gap1);
                }
            }
            if (in && !on) { run = x; on = 1; }
            if (!in && on) { fill(r, cx + run, cy + y, x - run, 1); on = 0; }
        }
    }
    /* the head: the arc runs anticlockwise from gap1 round to gap0, so it ends at gap0, pointing on
     * into the opening */
    float a = gap0 * PI / 180.0f, ex = cosf(a) * R, ey = -sinf(a) * R;
    float tx = -sinf(a), ty = -cosf(a);                 /* the anticlockwise tangent (screen y down) */
    float nx = cosf(a), ny = -sinf(a);                  /* outwards */
    float hw = t * 1.25f, hl = t * 1.5f;
    float P[6] = { (ex + nx * hw) / s, (ey + ny * hw) / s, (ex - nx * hw) / s, (ey - ny * hw) / s,
                   (ex + tx * hl) / s, (ey + ty * hl) / s };
    poly(r, P, 3, cx, cy, (float)s);
}

/* ------------------------------------------------------------------ text */
static int font_ready(MenuUI *u, SDL_Renderer *ren)
{
    if (u->font && u->font_ren == ren) return 1;
    if (u->font) SDL_DestroyTexture(u->font);
    u->font = NULL;
    int W = MENUFONT_GLYPHS * MENUFONT_W, H = MENUFONT_H;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return 0;
    SDL_LockSurface(s);
    for (int g = 0; g < MENUFONT_GLYPHS; g++)
        for (int y = 0; y < H; y++)
            for (int x = 0; x < MENUFONT_W; x++) {
                Uint32 *px = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch) + g * MENUFONT_W + x;
                *px = (menufont_bits[g][y] & (0x80 >> x)) ? 0xFFFFFFFFu : 0x00FFFFFFu;
            }
    SDL_UnlockSurface(s);
    u->font = SDL_CreateTextureFromSurface(ren, s);
    SDL_FreeSurface(s);
    if (!u->font) return 0;
    SDL_SetTextureBlendMode(u->font, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(u->font, SDL_ScaleModeNearest);
    u->font_ren = ren;
    return 1;
}

/* draw at most `maxw` pixels of s (cut with "..": the layout never relies on it) */
static int text(MenuUI *u, SDL_Renderer *ren, const char *s, int x, int y, int sc, Rgb c, int a, int maxw)
{
    if (!u->font) return 0;
    int n = (int)strlen(s), cw = MENUFONT_W * sc;
    int fit = maxw > 0 ? maxw / cw : n;
    int cut = n > fit;
    if (cut) n = fit > 2 ? fit - 2 : fit;
    SDL_SetTextureColorMod(u->font, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(u->font, (Uint8)a);
    for (int i = 0; i < n + (cut && fit > 2 ? 2 : 0); i++) {
        char ch = i < n ? s[i] : '.';
        unsigned g = (unsigned char)ch;
        if (g < MENUFONT_FIRST || g >= MENUFONT_FIRST + MENUFONT_GLYPHS) g = '?';
        SDL_Rect src = { (int)(g - MENUFONT_FIRST) * MENUFONT_W, 0, MENUFONT_W, MENUFONT_H };
        SDL_Rect dst = { x + i * cw, y, cw, MENUFONT_H * sc };
        SDL_RenderCopy(ren, u->font, &src, &dst);
    }
    return n * cw;
}
static int tw(const char *s, int sc) { return menufont_text_width(s, sc); }
/* the scale a value is drawn at: the row's, one step smaller when that does not fit (a long name) */
static int fit(const char *s, int sc, int w) { return sc > 1 && tw(s, sc) > w ? sc - 1 : sc; }
/* the largest scale <= sc at which s fits w (down to 1) */
static int fit_all(const char *s, int sc, int w) { while (sc > 1 && tw(s, sc) > w) sc--; return sc; }
/* the y that centres a line of scale sc in a band [y, y+h) (on the cap height, not the cell) */
static int mid(int y, int h, int sc) { return y + (h - (MENUFONT_ASCENT + 1) * sc) / 2 - sc; }

/* ------------------------------------------------------------- the rows */
static int is_value(int k) { return k == MK_TOGGLE || k == MK_CHOICE || k == MK_SLIDER; }

static void slider(MenuUI *u, SDL_Renderer *ren, const MenuRow *r, int i, const MenuHost *h, int thick)
{
    (void)h;
    const MenuLayout *L = &u->L;
    int x0, x1, y;
    menu_track(L, i, &x0, &x1, &y);
    const MenuItem *it = r->it;
    int v = r->v;
    int span = it->hi - it->lo;
    int kx = x0 + (span ? (int)((long)(x1 - x0) * (v - it->lo) / span) : 0);
    col(ren, EDGE, 255); fill(ren, x0, y - thick / 2, x1 - x0, thick);
    col(ren, r->enabled ? TEAL : OFF, 255); fill(ren, x0, y - thick / 2, kx - x0, thick);
    int kr = L->mobile ? L->row_h / 6 : L->row_h / 4;
    col(ren, r->enabled ? TEAL : OFF, 255); disc(ren, kx, y, kr);
    col(ren, NAVY, 255); disc(ren, kx, y, kr / 3);
}

static void arrows(MenuUI *u, SDL_Renderer *ren, int rx, int ry, int rw, int rh, int enabled, int round)
{
    const MenuLayout *L = &u->L;
    int vx = rx + rw - L->value_w, aw = L->arrow_w;
    int lx = vx + aw / 2, rxx = rx + rw - aw / 2, cy = ry + rh / 2;
    if (round) {
        col(ren, DEEP, 255); disc(ren, lx, cy, aw * 2 / 5); disc(ren, rxx, cy, aw * 2 / 5);
    }
    col(ren, enabled ? TEAL : OFF, 255);
    int hh = round ? aw / 6 : aw / 3;
    tri(ren, lx, cy, hh, -1);
    tri(ren, rxx, cy, hh, +1);
}

/* #163: is row i's square the armed quick save?  And what the row says then, by the input that armed it */
static int armed_row(const MenuUI *u, int i) { return menu_armed(&u->m) && menu_cursor(&u->m) == i; }
static const char *arm_text(const MenuUI *u)
{
    switch (u->arm_src) {
    case MENU_SRC_TOUCH: return "Tap again to overwrite";
    case MENU_SRC_MOUSE: return u->L.mobile ? "Tap again to overwrite" : "Click again to overwrite";
    case MENU_SRC_PAD:   return "A again to overwrite";
    default:             return "Enter again to overwrite";
    }
}

/* #160: a split row's square.  #163: two squares that cannot be mistaken for each other: save a gold
 * arrow down into a tray on a warm square, load a teal circular restore arrow on a cool one, each
 * with its name under it where there is room (the phone layout); the focus a ring in the square's
 * own colour.  An armed save turns red, with a bar along its top that runs out as its two seconds do. */
static void quick_square(MenuUI *u, SDL_Renderer *ren, int i, int focus, int pressed, int bw, int rad)
{
    const MenuLayout *L = &u->L;
    const MenuRow *r = &u->m.row[i];
    int qx, qy, qw, qh;
    if (!menu_quick_rect(L, i, &qx, &qy, &qw, &qh)) return;
    int save = r->it->id == MI_SAVE_SLOT, armed = save && armed_row(u, i);
    Rgb accent = save ? GOLD : TEAL, edge = save ? WARM_EDGE : COOL_EDGE, bg = save ? WARM_BG : COOL_BG, ic = accent;
    if (armed) { accent = edge = CRIMSON; bg = ARM_BG; ic = ARM_TXT; }
    if (!r->quick) { edge = EDGE; bg = DEEP; ic = OFF; }
    if (pressed && !armed) bg = EDGE;
    int b = focus || armed ? bw * 2 + 1 : bw;
    box(ren, qx, qy, qw, qh, rad, b, focus || armed ? accent : edge, 255, bg, r->quick ? 255 : 150);
    const char *name = save ? "SAVE" : "LOAD";
    int ls = qh * 22 / 100 / MENUFONT_H;               /* the name: about a fifth of the square, crisp */
    int label = L->mobile && ls >= 1 && tw(name, ls) <= qw - 2 * b - 2;
    int cy = label ? qy + qh * 38 / 100 : qy + qh / 2, hs = label ? qh * 25 / 100 : qh * 34 / 100;
    col(ren, ic, 255);
    if (save) icon_save(ren, qx + qw / 2, cy, hs); else icon_load(ren, qx + qw / 2, cy, hs);
    if (label) text(u, ren, name, qx + (qw - tw(name, ls)) / 2, qy + qh - qh * 9 / 100 - (MENUFONT_ASCENT + 1) * ls, ls, ic, 255, qw);
    if (armed) {                                       /* the time left to confirm, a bar along the top (the name is at the foot) */
        Uint32 el = SDL_GetTicks() - u->arm_t;
        int left = el >= MENU_ARM_MS ? 0 : (int)(MENU_ARM_MS - el);
        int bx = qx + b + rad / 2, bwid = qw - 2 * (b + rad / 2), bh = qh / 16 > 2 ? qh / 16 : 2;
        col(ren, CRIMSON, 255); fill(ren, bx, qy + b + 1, (int)((long)bwid * left / MENU_ARM_MS), bh);
    }
}

/* #160: the row of a split row: the page's part (label, the quick slot's time, the gold arrow), then the square */
static void draw_split(MenuUI *u, SDL_Renderer *ren, int i, int focus, int sub, int pressed)
{
    const MenuLayout *L = &u->L;
    const MenuRow *r = &u->m.row[i];
    int rx, ry, rw, rh;
    if (!menu_row_rect(L, i, &rx, &ry, &rw, &rh)) return;
    int sc = L->scale, mw = rw - L->quick_w - L->quick_gap, cy = ry + rh / 2;
    int pad, aw, lw;
    int save = r->it->id == MI_SAVE_SLOT, armed = save && armed_row(u, i);
    if (L->mobile) {
        int bw = rh / 30 > 1 ? rh / 30 : 1;
        pad = rh / 3;
        box(ren, rx, ry, mw, rh, rh / 2, focus && !sub ? bw * 2 + 1 : bw, focus && !sub ? GOLD : EDGE, 255, pressed == MH_ROW ? EDGE : BTN, 255);
        aw = rh / 4;
        if (armed) {                                 /* #163: the row says what the next tap does, in the square's red */
            const char *msg = arm_text(u);
            int ms = fit_all(msg, sc, mw - 3 * pad - aw);
            lw = text(u, ren, msg, rx + pad, mid(ry, rh, ms), ms, ARM_TXT, 255, mw - 3 * pad - aw);
        } else lw = text(u, ren, r->label, rx + pad, mid(ry, rh, sc), sc, TEXT, 255, mw - 2 * pad);
        col(ren, GOLD, 255); tri(ren, rx + mw - pad - rh / 8, cy, rh / 7, +1);
        quick_square(u, ren, i, focus && sub, pressed == MH_QUICK, bw, rh / 4);
    } else {
        pad = 6 * sc;
        if (focus && !sub) { col(ren, BTN, 255); fill(ren, rx, ry, mw, rh); col(ren, GOLD, 255); fill(ren, rx, ry, 2 * sc, rh); }
        if (focus && sub) { col(ren, armed ? CRIMSON : save ? WARM_EDGE : COOL_EDGE, 255); fill(ren, rx, ry, 2 * sc, rh); }
        lw = text(u, ren, r->label, rx + pad, mid(ry, rh, sc), sc, TEXT, 255, mw - 2 * pad);
        aw = 3 * sc;
        if (armed) {                                 /* #163: in place of the hotkey and the time */
            const char *msg = arm_text(u);
            int x0 = rx + pad + lw + 2 * MENUFONT_W * sc, x1 = rx + mw - pad - aw - MENUFONT_W * sc;
            int ms = fit_all(msg, sc, x1 - x0), w = tw(msg, ms);
            if (w > x1 - x0) w = x1 - x0;
            if (w > 0) text(u, ren, msg, x1 - w, mid(ry, rh, ms), ms, ARM_TXT, 255, w);
        } else if (r->it->hint) {                    /* the hotkey, where every row has it */
            int hw = tw(r->it->hint, sc), hx = rx + rw - L->value_w - pad - hw;
            if (hx > rx + pad + lw + 2 * MENUFONT_W * sc) text(u, ren, r->it->hint, hx, mid(ry, rh, sc), sc, DIM, 200, hw);
        }
        col(ren, GOLD, 255); tri(ren, rx + mw - pad, cy, 3 * sc, +1);
        quick_square(u, ren, i, focus && sub, 0, sc, 2 * sc);
    }
    /* the quick slot's time ("empty" or when), right-aligned before the arrow, smaller when it must be;
     * #163: in the square's colour (save gold, load teal) */
    if (r->value[0] && !armed) {
        int vx0 = L->mobile ? rx + pad + lw + 2 * MENUFONT_W * sc : rx + mw - L->value_w + L->quick_w;
        int vx1 = rx + mw - pad - aw - MENUFONT_W * sc, vs = fit_all(r->value, sc, vx1 - vx0);
        int w = tw(r->value, vs);
        if (w > vx1 - vx0) w = vx1 - vx0;
        if (w > 0) text(u, ren, r->value, vx1 - w, mid(ry, rh, vs), vs, r->quick ? (save ? GOLD : TEAL) : OFF, 255, w);
    }
}

static void draw_row_mobile(MenuUI *u, SDL_Renderer *ren, int i, int focus, int pressed)
{
    const MenuLayout *L = &u->L;
    const MenuRow *r = &u->m.row[i];
    const MenuItem *it = r->it;
    int rx, ry, rw, rh;
    if (!menu_row_rect(L, i, &rx, &ry, &rw, &rh)) return;
    if (it->kind == MK_SPLIT) { draw_split(u, ren, i, focus, u->m.sub, pressed); return; }
    int sc = L->scale, pad = rh / 3, bw = rh / 30 > 1 ? rh / 30 : 1;
    Rgb tc = r->enabled ? TEXT : OFF;
    if (it->kind == MK_INFO || it->kind == MK_INFOLIST) {
        int kind = it->kind == MK_INFOLIST ? r->v : MENU_INFO_ROW;
        if (kind != MENU_INFO_TEXT || focus) { col(ren, focus ? GOLD : EDGE, 255); fill(ren, rx + pad, ry + rh - 1, rw - 2 * pad, 1); }
        if (kind == MENU_INFO_TEXT || (kind == MENU_INFO_HEAD && !r->value[0])) {   /* #149: a whole-width line */
            text(u, ren, r->label, rx + pad, mid(ry, rh, sc), sc, kind == MENU_INFO_HEAD ? GOLD : SOFT, 255, rw - 2 * pad);
            return;
        }
        /* the value takes what it needs (up to 60%), the label the rest (#149: long item names) */
        int avail = rw - 2 * pad, vw = tw(r->value, sc);
        if (vw > avail * 6 / 10) vw = avail * 6 / 10;
        text(u, ren, r->label, rx + pad, mid(ry, rh, sc), sc, kind == MENU_INFO_HEAD || focus ? GOLD : r->value[0] ? DIM : TEXT, 255,
             avail - vw - (vw ? MENUFONT_W * sc : 0));
        text(u, ren, r->value, rx + rw - pad - vw, mid(ry, rh, sc), sc, TEAL, 255, vw);
        return;
    }
    Rgb fillc = BTN, edge = EDGE;
    if (it->id == MI_RESUME) { fillc = GREEN_BG; tc = GREEN; }
    if (it->id == MI_QUIT) tc = CRIMSON;
    if (pressed) fillc = EDGE;
    if (focus) { edge = GOLD; bw = bw * 2 + 1; }
    box(ren, rx, ry, rw, rh, rh / 2, bw, edge, 255, fillc, r->enabled ? 255 : 150);
    int lx = rx + pad;
    int lmax = (is_value(it->kind) || (it->kind == MK_ACTION && r->value[0]) ? rw - L->value_w : rw - pad) - pad;
    int lw = text(u, ren, r->label, lx, mid(ry, rh, sc), sc, tc, 255, lmax);
    int cy = ry + rh / 2;
    switch (it->kind) {
    case MK_TOGGLE: {
        int sw = rh, sh = rh / 2, sx = rx + rw - pad - sw, sy = cy - sh / 2, on = r->v != 0;
        box(ren, sx, sy, sw, sh, sh / 2, bw > 2 ? 2 : bw, on ? GREEN : EDGE, 255, on ? GREEN_BG : DEEP, 255);
        col(ren, on ? GREEN : OFF, 255);
        disc(ren, on ? sx + sw - sh / 2 : sx + sh / 2, cy, sh / 2 - sh / 8);
        break;
    }
    case MK_CHOICE: {
        arrows(u, ren, rx, ry, rw, rh, r->enabled, 1);
        int vx = rx + rw - L->value_w + L->arrow_w, vw = L->value_w - 2 * L->arrow_w, vs = fit(r->value, sc, vw);
        int w = tw(r->value, vs);
        if (w > vw) w = vw;
        text(u, ren, r->value, vx + (vw - w) / 2, mid(ry, rh, vs), vs, r->enabled ? TEAL : OFF, 255, vw);
        break;
    }
    case MK_SLIDER:
        arrows(u, ren, rx, ry, rw, rh, r->enabled, 1);
        slider(u, ren, r, i, NULL, rh / 14 > 2 ? rh / 14 : 2);
        text(u, ren, r->value, lx + lw + sc * MENUFONT_W, mid(ry, rh, sc), sc, TEAL, 255, rw - L->value_w - lw - 2 * pad);
        break;
    case MK_SUBMENU:
        col(ren, GOLD, 255); tri(ren, rx + rw - pad - rh / 8, cy, rh / 7, +1);
        break;
    case MK_BACK:
        col(ren, DIM, 255); tri(ren, rx + rw - pad - rh / 8, cy, rh / 7, -1);
        break;
    case MK_ACTION:
        if (r->value[0]) {
            int w = tw(r->value, sc);
            if (w > L->value_w - pad) w = L->value_w - pad;
            text(u, ren, r->value, rx + rw - pad - w, mid(ry, rh, sc), sc, r->enabled ? TEAL : OFF, 255, L->value_w - pad);
        }
        break;
    default: break;
    }
}

static void draw_row_desktop(MenuUI *u, SDL_Renderer *ren, int i, int focus)
{
    const MenuLayout *L = &u->L;
    const MenuRow *r = &u->m.row[i];
    const MenuItem *it = r->it;
    int rx, ry, rw, rh;
    if (!menu_row_rect(L, i, &rx, &ry, &rw, &rh)) return;
    if (it->kind == MK_SPLIT) { draw_split(u, ren, i, focus, u->m.sub, MH_NONE); return; }
    int sc = L->scale, pad = 6 * sc;
    Rgb tc = r->enabled ? TEXT : OFF;
    if (it->id == MI_RESUME && r->enabled) tc = GREEN;
    if (it->id == MI_QUIT) tc = CRIMSON;
    if (focus) {
        col(ren, BTN, 255); fill(ren, rx, ry, rw, rh);
        col(ren, GOLD, 255); fill(ren, rx, ry, 2 * sc, rh);
    }
    int info = it->kind == MK_INFO || it->kind == MK_INFOLIST;
    int kind = it->kind == MK_INFOLIST ? r->v : MENU_INFO_ROW;
    int lmax = rw - L->value_w - pad;
    if (kind == MENU_INFO_TEXT || (kind == MENU_INFO_HEAD && !r->value[0])) {    /* #149: a whole-width line */
        text(u, ren, r->label, rx + pad, mid(ry, rh, sc), sc, kind == MENU_INFO_HEAD ? GOLD : SOFT, 255, rw - 2 * pad);
        return;
    }
    int ivw = 0;
    if (info) {                                      /* the value takes what it needs (up to 60%), the label the rest */
        int avail = rw - 2 * pad;
        ivw = tw(r->value, sc);
        if (ivw > avail * 6 / 10) ivw = avail * 6 / 10;
        lmax = avail - ivw - (ivw ? MENUFONT_W * sc : 0);
    }
    int lw = text(u, ren, r->label, rx + pad, mid(ry, rh, sc), sc,
                  kind == MENU_INFO_HEAD ? GOLD : info && r->value[0] ? DIM : info && it->kind == MK_INFOLIST ? TEXT : info ? DIM : tc, 255, lmax);
    if (it->hint && !info) {                         /* the hotkey that does the same, right-aligned in the label column */
        int hw = tw(it->hint, sc);
        int hx = rx + rw - L->value_w - pad - hw;
        if (hx > rx + pad + lw + 2 * MENUFONT_W * sc) text(u, ren, it->hint, hx, mid(ry, rh, sc), sc, DIM, 200, hw);
    }
    int vx = rx + rw - L->value_w, vw = L->value_w;
    switch (it->kind) {
    case MK_TOGGLE: case MK_CHOICE: {
        arrows(u, ren, rx, ry, rw, rh, r->enabled, 0);
        int inner = vw - 2 * L->arrow_w, vs = fit(r->value, sc, inner), w = tw(r->value, vs);
        if (w > inner) w = inner;
        Rgb vc = !r->enabled ? OFF : it->kind == MK_TOGGLE ? (r->v ? GREEN : DIM) : TEAL;
        text(u, ren, r->value, vx + L->arrow_w + (inner - w) / 2, mid(ry, rh, vs), vs, vc, 255, inner);
        break;
    }
    case MK_SLIDER:
        arrows(u, ren, rx, ry, rw, rh, r->enabled, 0);
        slider(u, ren, r, i, NULL, sc);
        text(u, ren, r->value, rx + pad + lw + MENUFONT_W * sc, mid(ry, rh, sc), sc, TEAL, 255, lmax - lw);
        break;
    case MK_SUBMENU:
        col(ren, GOLD, 255); tri(ren, rx + rw - pad, ry + rh / 2, 3 * sc, +1);
        break;
    case MK_INFO: case MK_INFOLIST:
        if (r->value[0]) text(u, ren, r->value, rx + rw - pad - ivw, mid(ry, rh, sc), sc, r->enabled ? TEAL : OFF, 255, ivw);
        break;
    case MK_ACTION:
        if (r->value[0]) {
            int w = tw(r->value, sc);
            if (w > vw - pad) w = vw - pad;
            text(u, ren, r->value, rx + rw - pad - w, mid(ry, rh, sc), sc, r->enabled ? TEAL : OFF, 255, vw - pad);
        }
        break;
    default: break;
    }
}

static void scrollbar(MenuUI *u, SDL_Renderer *ren)
{
    const MenuLayout *L = &u->L;
    if (u->m.nrows <= L->nvis) return;
    int x = L->px + L->pw - (L->mobile ? L->row_h / 10 : 3 * L->scale), w = L->mobile ? L->row_h / 20 + 1 : L->scale + 1;
    int y0 = L->list_y, h = L->nvis * (L->row_h + L->row_gap);
    col(ren, EDGE, 200); fill(ren, x, y0, w, h);
    int th = h * L->nvis / u->m.nrows, ty = y0 + (h - th) * L->top / (u->m.nrows - L->nvis);
    col(ren, GOLD, 220); fill(ren, x, ty, w, th);
}

static void relayout(MenuUI *u, SDL_Renderer *ren)
{
    int ow = 0, oh = 0;
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    u->out_w = ow; u->out_h = oh;
    menu_layout(&u->L, &u->m, ow, oh, u->layout, u->keep_top);
}

void menu_ui_draw(MenuUI *u, const MenuHost *h, SDL_Renderer *ren)
{
    if (!u->m.open || !font_ready(u, ren)) return;
    menu_refresh(&u->m, h);                          /* live values: a hotkey pressed while it is up shows at once */
    if (menu_armed(&u->m) && SDL_GetTicks() - u->arm_t >= MENU_ARM_MS) menu_disarm(&u->m);   /* #163: the confirm ran out */
    relayout(u, ren);
    const MenuLayout *L = &u->L;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, L->mobile ? 150 : 110);
    fill(ren, 0, 0, L->win_w, L->win_h);
    int page = menu_page(&u->m), cur = menu_cursor(&u->m);
    const char *title = menu_page_title(page);
    if (L->mobile) {
        int bw = L->row_h / 30 > 1 ? L->row_h / 30 : 1;
        box(ren, L->px, L->py, L->pw, L->ph, L->row_h / 3, bw * 2, EDGE, 255, NAVY, 245);
        /* the title bar: a round back button (on the main page it resumes), the page name in gold */
        col(ren, BTN, 255); disc(ren, L->back_x, L->back_y, L->back_r);
        col(ren, GOLD, 255); tri(ren, L->back_x, L->back_y, L->back_r / 3, -1);
        int ts = L->title_scale, w = tw(title, ts);
        int tx = L->px + (L->pw - w) / 2;
        if (tx < L->back_x + L->back_r * 2) tx = L->back_x + L->back_r * 2;
        text(u, ren, title, tx, mid(L->py, L->title_h, ts), ts, GOLD, 255, L->px + L->pw - tx - L->back_r);
        if (page == MP_MAIN) {                       /* the game's name, small, on the right */
            int ss = L->scale > 1 ? L->scale - 1 : 1;
            int zw = tw("ZELIARD", ss);
            text(u, ren, "ZELIARD", L->px + L->pw - zw - L->row_h / 3, mid(L->py, L->title_h, ss), ss, TEAL, 200, zw);
        }
        col(ren, EDGE, 255); fill(ren, L->px + L->row_h / 4, L->list_y - 1, L->pw - L->row_h / 2, bw);
    } else {
        int s = L->scale;
        box(ren, L->px, L->py, L->pw, L->ph, 3 * s, s, GOLD, 170, (Rgb){ 12, 14, 24 }, 235);
        int ts = L->title_scale, w = tw(title, ts);
        text(u, ren, title, L->px + (L->pw - w) / 2, mid(L->py, L->title_h, ts), ts, GOLD, 255, L->pw);
        if (page == MP_MAIN) text(u, ren, "Zeliard", L->px + 8 * s, mid(L->py, L->title_h, s), s, DIM, 200, L->pw / 4);
        col(ren, EDGE, 255); fill(ren, L->px + 6 * s, L->list_y - s, L->pw - 12 * s, s);
        int leg = page >= MP_LEG_ITEMS && page <= MP_LEG_ENEMIES;     /* #149: the legend's pages */
        const MenuRow *cr = cur >= 0 && cur < u->m.nrows ? &u->m.row[cur] : NULL;
        int save = cr && cr->it->kind == MK_SPLIT && cr->it->id == MI_SAVE_SLOT;
        /* #163: Esc closes (remembering the place), Backspace / Left go up a page */
        const char *help = page == MP_QUIT ? "Enter: choose   Esc: keep playing   Q: quit"
                         : leg ? "Up/Down PgUp/PgDn: scroll  Left/Right: entry"
                         : armed_row(u, cur) ? (u->arm_src == MENU_SRC_MOUSE ? "Click again: overwrite   elsewhere: cancel"
                                              : u->arm_src == MENU_SRC_PAD ? "A again: overwrite   other buttons: cancel"
                                              : "Enter again: overwrite   other keys: cancel")
                         : cr && cr->it->kind == MK_SPLIT && u->m.sub ? (save ? "Enter: quick save   Left: back to the row" : "Enter: quick load   Left: back to the row")
                         : cr && cr->it->kind == MK_SPLIT && cr->quick ? (save ? "Enter: open   Right: quick save   Esc: close" : "Enter: open   Right: quick load   Esc: close")   /* #160 */
                         : u->m.depth > 0 ? "Enter: OK   Left/Bksp: back   Esc: close"
                               : "Arrows: move / change   Enter: OK   Esc: close";
        int sc = s, hw = tw(help, sc);
        text(u, ren, help, L->px + (L->pw - hw) / 2, mid(L->py + L->ph - L->footer_h, L->footer_h, sc), sc, DIM, 220, L->pw - 8 * s);
    }
    for (int i = L->top; i < u->m.nrows && i < L->top + L->nvis; i++) {
        if (L->mobile) draw_row_mobile(u, ren, i, i == cur, u->fdown && !u->fscrolled && !u->fdrag && u->frow == i ? (u->fpart ? u->fpart : MH_ROW) : 0);
        else draw_row_desktop(u, ren, i, i == cur);
    }
    scrollbar(u, ren);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}

/* ----------------------------------------------------------------- input */
static int nav(MenuUI *u, const MenuHost *h, int n)
{
    u->keep_top = 0;
    return menu_nav(&u->m, h, n);
}

/* a tap / click on part `part` of row i */
static int press(MenuUI *u, const MenuHost *h, int i, int part, int x)
{
    if (part == MH_TITLE_BACK) return nav(u, h, MN_BACK);
    if (part == MH_OUTSIDE) return nav(u, h, MN_CLOSE);           /* #163: a tap outside the panel closes it, remembering */
    if (i < 0) return MR_NONE;
    if (part == MH_LEFT) return menu_step(&u->m, h, i, -1);
    if (part == MH_RIGHT) return menu_step(&u->m, h, i, +1);
    if (part == MH_TRACK) return menu_set_value(&u->m, h, i, menu_track_value(&u->L, u->m.row[i].it, i, x));
    if (part == MH_QUICK) return menu_quick(&u->m, h, i);          /* #160: the split row's square */
    const MenuItem *it = u->m.row[i].it;
    if (it->kind == MK_SLIDER) return menu_focus(&u->m, i);
    int r = menu_activate(&u->m, h, i);
    if (r == MR_PAGE) u->keep_top = 0;
    return r;
}

static void to_out(SDL_Window *win, const MenuUI *u, int *x, int *y)
{
    int ww = 0, wh = 0;
    if (win) SDL_GetWindowSize(win, &ww, &wh);
    if (ww > 0 && wh > 0 && u->out_w > 0) { *x = *x * u->out_w / ww; *y = *y * u->out_h / wh; }
}

static int event(MenuUI *u, const MenuHost *h, const SDL_Event *e, SDL_Window *win, SDL_Renderer *ren)
{
    if (!u->out_w) relayout(u, ren);
    switch (e->type) {
    case SDL_KEYDOWN:
        switch (e->key.keysym.sym) {
        case SDLK_UP: case SDLK_KP_8:     return nav(u, h, MN_UP);
        case SDLK_DOWN: case SDLK_KP_2:   return nav(u, h, MN_DOWN);
        case SDLK_LEFT: case SDLK_KP_4:   return nav(u, h, MN_LEFT);
        case SDLK_RIGHT: case SDLK_KP_6:  return nav(u, h, MN_RIGHT);
        case SDLK_HOME:                   return nav(u, h, MN_HOME);
        case SDLK_END:                    return nav(u, h, MN_END);
        case SDLK_PAGEUP:   for (int k = 0; k < u->L.nvis - 1; k++) nav(u, h, MN_UP); return MR_MOVED;
        case SDLK_PAGEDOWN: for (int k = 0; k < u->L.nvis - 1; k++) nav(u, h, MN_DOWN); return MR_MOVED;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
            if (e->key.repeat) return MR_NONE;
            if (e->key.keysym.mod & KMOD_ALT) return -1;   /* Alt+Enter stays fullscreen */
            return nav(u, h, MN_OK);
        case SDLK_ESCAPE: case SDLK_AC_BACK:          /* #163: Esc and Android Back close it, remembering the place */
            if (e->key.repeat) return MR_NONE;
            return nav(u, h, MN_CLOSE);
        case SDLK_BACKSPACE:                          /* ...Backspace goes up a page, as the round back button */
            if (e->key.repeat) return MR_NONE;
            return nav(u, h, MN_BACK);
        default: return -1;
        }
    case SDL_CONTROLLERBUTTONDOWN:
        switch (e->cbutton.button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:    return nav(u, h, MN_UP);
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  return nav(u, h, MN_DOWN);
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  return nav(u, h, MN_LEFT);
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return nav(u, h, MN_RIGHT);
        case SDL_CONTROLLER_BUTTON_A:          return nav(u, h, MN_OK);
        case SDL_CONTROLLER_BUTTON_B:          return nav(u, h, MN_BACK);
        case SDL_CONTROLLER_BUTTON_BACK:       return nav(u, h, MN_CLOSE);     /* #163: Back / View closes it, remembering */
        case SDL_CONTROLLER_BUTTON_START:      menu_ui_hide(u); return MR_CLOSE;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  for (int k = 0; k < u->L.nvis - 1; k++) nav(u, h, MN_UP); return MR_MOVED;     /* a page at a time (#149) */
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: for (int k = 0; k < u->L.nvis - 1; k++) nav(u, h, MN_DOWN); return MR_MOVED;
        default: return MR_NONE;                     /* the pad belongs to the menu while it is up */
        }
    case SDL_MOUSEMOTION: {
        if (e->motion.which == SDL_TOUCH_MOUSEID) return MR_NONE;   /* fingers come as finger events */
        int x = e->motion.x, y = e->motion.y, part;
        to_out(win, u, &x, &y);
        if (u->mdrag) return menu_set_value(&u->m, h, u->frow, menu_track_value(&u->L, u->m.row[u->frow].it, u->frow, x));
        int i = menu_hit(&u->L, &u->m, x, y, &part);
        if (i >= 0) { u->keep_top = 1; return menu_focus_sub(&u->m, i, part == MH_QUICK); }
        return MR_NONE;
    }
    case SDL_MOUSEBUTTONDOWN: {
        if (e->button.which == SDL_TOUCH_MOUSEID) return MR_NONE;
        if (e->button.button == SDL_BUTTON_RIGHT) return nav(u, h, MN_BACK);
        if (e->button.button == SDL_BUTTON_X1) return nav(u, h, MN_CLOSE);     /* #163: the mouse's Back button, as Esc */
        if (e->button.button != SDL_BUTTON_LEFT) return MR_NONE;
        int x = e->button.x, y = e->button.y, part;
        to_out(win, u, &x, &y);
        int i = menu_hit(&u->L, &u->m, x, y, &part);
        if (part == MH_OUTSIDE) { u->mout = 1; return MR_NONE; }      /* #163: closes on the release, if still outside */
        if (part == MH_TRACK) { u->mdrag = 1; u->frow = i; }
        u->keep_top = 1;
        return press(u, h, i, part, x);
    }
    case SDL_MOUSEBUTTONUP: {
        if (e->button.which == SDL_TOUCH_MOUSEID) return MR_NONE;
        u->mdrag = 0;
        if (e->button.button != SDL_BUTTON_LEFT || !u->mout) return MR_NONE;
        u->mout = 0;
        int x = e->button.x, y = e->button.y, part;
        to_out(win, u, &x, &y);
        menu_hit(&u->L, &u->m, x, y, &part);
        return part == MH_OUTSIDE ? nav(u, h, MN_CLOSE) : MR_NONE;
    }
    case SDL_MOUSEWHEEL:
        if (e->wheel.which == SDL_TOUCH_MOUSEID) return MR_NONE;
        u->keep_top = 1;
        menu_scroll(&u->m, &u->L, e->wheel.y > 0 ? -1 : e->wheel.y < 0 ? 1 : 0);
        return MR_MOVED;
    case SDL_FINGERDOWN: {
        if (u->fdown) return MR_NONE;                /* one finger drives the menu */
        int x = (int)(e->tfinger.x * (float)u->out_w), y = (int)(e->tfinger.y * (float)u->out_h), part;
        u->fdown = 1; u->fid = (long long)e->tfinger.fingerId;
        u->fx0 = x; u->fy0 = y; u->fscrolled = 0; u->fscroll_px = 0; u->fdrag = 0;
        u->frow = menu_hit(&u->L, &u->m, x, y, &part);
        u->fpart = part;
        if (part == MH_TRACK) { u->fdrag = 1; u->keep_top = 1; return menu_set_value(&u->m, h, u->frow, menu_track_value(&u->L, u->m.row[u->frow].it, u->frow, x)); }
        return MR_NONE;
    }
    case SDL_FINGERMOTION: {
        if (!u->fdown || (long long)e->tfinger.fingerId != u->fid) return MR_NONE;
        int x = (int)(e->tfinger.x * (float)u->out_w), y = (int)(e->tfinger.y * (float)u->out_h);
        if (u->fdrag) return menu_set_value(&u->m, h, u->frow, menu_track_value(&u->L, u->m.row[u->frow].it, u->frow, x));
        int dy = y - u->fy0, step = u->L.row_h + u->L.row_gap;
        if (!u->fscrolled && (dy > u->L.row_h / 3 || dy < -u->L.row_h / 3)) u->fscrolled = 1;
        if (u->fscrolled) {                          /* drag to scroll a long page, a row at a time */
            int want = -dy / step;
            if (want != u->fscroll_px) {
                u->keep_top = 1;
                menu_scroll(&u->m, &u->L, want - u->fscroll_px);
                u->fscroll_px = want;
            }
        }
        return MR_MOVED;
    }
    case SDL_FINGERUP: {
        if (!u->fdown || (long long)e->tfinger.fingerId != u->fid) return MR_NONE;
        u->fdown = 0;
        if (u->fdrag || u->fscrolled) { u->fdrag = 0; return MR_NONE; }
        int x = (int)(e->tfinger.x * (float)u->out_w), y = (int)(e->tfinger.y * (float)u->out_h), part;
        int i = menu_hit(&u->L, &u->m, x, y, &part);
        if (i != u->frow || part != u->fpart) return MR_NONE;   /* slid off the row: no tap */
        u->keep_top = 1;
        return press(u, h, i, part, x);
    }
    default: return -1;
    }
}
/* #163: which input an event is (the armed row's text names it), and when an arming happened */
int menu_ui_event(MenuUI *u, const MenuHost *h, const SDL_Event *e, SDL_Window *win, SDL_Renderer *ren)
{
    if (!u->m.open) return -1;
    int src = MENU_SRC_KEY;
    switch (e->type) {
    case SDL_CONTROLLERBUTTONDOWN: src = MENU_SRC_PAD; break;
    case SDL_FINGERDOWN: case SDL_FINGERUP: case SDL_FINGERMOTION: src = MENU_SRC_TOUCH; break;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEMOTION: case SDL_MOUSEWHEEL: src = MENU_SRC_MOUSE; break;
    default: break;
    }
    int r = event(u, h, e, win, ren);
    if (r == MR_ARMED) { u->arm_src = src; u->arm_t = SDL_GetTicks(); }
    return r;
}
#endif
