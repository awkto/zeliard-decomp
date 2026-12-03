/* touch.c — on-screen touch controls (issue #54); see touch.h. */
#include <string.h>
#include "touch.h"
#include "physics.h"

#define TOUCH_DEF_SIZE 100
#define TOUCH_DEF_OPACITY 50

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void set_ctl(TouchLayout *L, int id, int shape, int x, int y, int w, int h, const char *label)
{
    TouchCtl *c = &L->c[id];
    c->shape = shape; c->x = x; c->y = y; c->w = w; c->h = h;
    strncpy(c->label, label, sizeof c->label - 1);
    c->label[sizeof c->label - 1] = 0;
}
static void set_circle(TouchLayout *L, int id, int cx, int cy, int r, const char *label)
{
    set_ctl(L, id, TSH_CIRCLE, cx - r, cy - r, 2 * r, 2 * r, label);
}

enum { M_OVERLAY, M_BELOW, M_PILLARS };

/* #157: the stick and the buttons' height, TOUCH_HEIGHT_LOWEST .. TOUCH_HEIGHT_HIGHEST.  `lo` is the
 * lowest centre (the bottom of the room they have, clear of the gesture bar), `hi` the highest (just
 * under the strip / the pills above), `mi` what Middle gives; the steps between are linear on each side. */
static int height_pos(int level, int lo, int mi, int hi)
{
    if (hi > lo) hi = lo;                              /* no room: they stay where they were */
    if (mi > lo) mi = lo;
    if (mi < hi) mi = hi;
    int half = (TOUCH_HEIGHT_LEVELS - 1) / 2;          /* Middle */
    level = clampi(level, 0, TOUCH_HEIGHT_LEVELS - 1);
    if (level <= half) return lo - (lo - mi) * level / half;
    return mi - (mi - hi) * (level - half) / (TOUCH_HEIGHT_LEVELS - 1 - half);
}

/* the strip (Z 1..9 Y N) and the pills, in their left-to-right order */
static const char *const PILL_LABEL[TC_NPILLS] = { "", "ESC", "SAVE", "LOAD", "MAP", "SPD", "ENTER", "FF" };
static void strip_label(int i, char lb[2])
{
    lb[0] = i == 0 ? 'Z' : i <= 9 ? (char)('0' + i) : i == 10 ? 'Y' : 'N';
    lb[1] = 0;
}
static int strip_id(int i) { return i == 0 ? TC_ZOOM : TC_KEY0 + i - 1; }

/* The action cluster, as the shipped apps: SWORD and MAGIC side by side at the
 * bottom, the gold combo above between them, JUMP above to its left (the rows
 * are staggered by half a button).  (rx, by) = its right edge and bottom. */
static void action_cluster(TouchLayout *L, int rx, int by, int r)
{
    int magic_cx = rx - r, lower_cy = by - r;
    int sword_cx = magic_cx - r * 22 / 10, upper_cy = lower_cy - r * 22 / 10;
    set_circle(L, TC_MAGIC, magic_cx, lower_cy, r, "MAGIC");
    set_circle(L, TC_SWORD, sword_cx, lower_cy, r, "SWORD");
    set_circle(L, TC_COMBO, sword_cx + r * 11 / 10, upper_cy, r, "");
    set_circle(L, TC_JUMP, sword_cx - r * 11 / 10, upper_cy, r, "JUMP");
}
#define CLUSTER_W(r) ((r) * 53 / 10)     /* JUMP's left edge to MAGIC's right edge */
#define CLUSTER_H(r) ((r) * 42 / 10)

static void stick_at(TouchLayout *L, int cx, int cy, int r)
{
    L->stick_r = r; L->stick_cx = cx; L->stick_cy = cy;
    set_circle(L, TC_STICK, cx, cy, r, "");
}

static void labels(TouchLayout *L)
{
    for (int i = 0; i < TC_NSTRIP; i++) { char lb[2]; strip_label(i, lb); strncpy(L->c[strip_id(i)].label, lb, sizeof L->c[0].label); }
    for (int i = 0; i < TC_NPILLS; i++) strncpy(L->c[TC_PILL0 + i].label, PILL_LABEL[i], sizeof L->c[0].label);
    L->c[TC_GEAR].icon = TI_GEAR;
    L->c[TC_TURBO].icon = TI_FF;
    if (L->style == TST_MODERN) {            /* #154: the diamond's words and the pad's letters; START, ZOOM */
        static const struct { int id; const char *s; char b; } F[] = {
            { TC_JUMP, "JUMP", 'A' }, { TC_SWORD, "ATTACK", 'X' }, { TC_COMBO, "SWIPE", 'Y' }, { TC_MAGIC, "MAGIC", 'B' } };
        for (unsigned i = 0; i < sizeof F / sizeof F[0]; i++) { strncpy(L->c[F[i].id].label, F[i].s, sizeof L->c[0].label); L->c[F[i].id].badge = F[i].b; }
        strncpy(L->c[TC_ITEMS].label, "START", sizeof L->c[0].label);
        strncpy(L->c[TC_SPEED].label, "ZOOM", sizeof L->c[0].label);
        return;
    }
    L->c[TC_COMBO].icon = TI_UPDOWN;
    strncpy(L->c[TC_COMBO].sub, "SWORD", sizeof L->c[0].sub);
}

/* ------------------------------------------------- #154 the modern look */
int touch_ctl_in_style(int style, int id)
{
    if (style != TST_MODERN) return 1;
    return id != TC_ESC && id != TC_QSAVE && id != TC_QLOAD;
}

/* the face buttons as an Xbox diamond round (cx, cy): A JUMP bottom, X ATTACK left, Y SWIPE top, B MAGIC right.
 * The centres sit 1.6 r from the middle, so neighbours are 2.26 r apart: a quarter-radius of air between them. */
#define DIAMOND_D(r) ((r) * 16 / 10)
#define DIAMOND_W(r) (2 * DIAMOND_D(r) + 2 * (r))
static void diamond(TouchLayout *L, int cx, int cy, int r)
{
    int d = DIAMOND_D(r);
    set_circle(L, TC_JUMP,  cx, cy + d, r, "");
    set_circle(L, TC_SWORD, cx - d, cy, r, "");
    set_circle(L, TC_COMBO, cx, cy - d, r, "");
    set_circle(L, TC_MAGIC, cx + d, cy, r, "");
}

/* the system pills: gear and START at the left, MAP, ZOOM (TC_SPEED) and FF at the right of a row
 * from x0 to x1 at y; bw x bh each, gap g */
static void system_row(TouchLayout *L, int x0, int x1, int y, int bw, int bh, int g)
{
    set_ctl(L, TC_GEAR,  TSH_RECT, x0, y, bw, bh, "");
    set_ctl(L, TC_ITEMS, TSH_RECT, x0 + bw + g, y, bw, bh, "");
    set_ctl(L, TC_TURBO, TSH_RECT, x1 - bw, y, bw, bh, "");
    set_ctl(L, TC_SPEED, TSH_RECT, x1 - 2 * bw - g, y, bw, bh, "");
    set_ctl(L, TC_MAP,   TSH_RECT, x1 - 3 * bw - 2 * g, y, bw, bh, "");
}

/* Portrait: the system row right under the picture (out of the thumbs' way, never pressed by
 * accident), the strip under it (empty in play unless the game prompts or the speed strip is on),
 * then the big stick and the diamond low in the panel where the thumbs rest, clear of the
 * gesture bar.  Stick r = 0.19w, buttons r = 0.095w at 100%.  #160 touch.pills=bottom: the strip
 * right under the picture, the system row at the foot (0.045w above the bottom edge plus the pad,
 * clear of the gesture bar), the stick and the diamond between them; Lowest sits just above the row. */
static void build_below_modern(TouchLayout *L, int w, int h, int size_pct)
{
    int top = L->cy + L->ch;
    int pad = w * 25 / 1000, gap = w * 12 / 1000, nudge = w * 30 / 1000;
    if (pad < 2) pad = 2;
    L->panel = 1; L->panel_y = top;
    int maxh = h * 45 / 1000;
    int bw = w * 16 / 100, bh = w * 8 / 100;
    if (bh > maxh) bh = maxh;
    int bottom = L->pills == TOUCH_PILLS_BOTTOM;
    int py = bottom ? h - pad - w * 45 / 1000 - bh : top + pad;
    system_row(L, pad, w - pad, py, bw, bh, gap);
    int nw = (w - 2 * pad - gap * (TC_NSTRIP - 1)) / TC_NSTRIP;
    int nh = nw * 115 / 100;
    if (nh > maxh) nh = maxh;
    int ny = bottom ? top + pad : py + bh + 2 * gap;
    for (int i = 0; i < TC_NSTRIP; i++) set_ctl(L, strip_id(i), TSH_RECT, pad + i * (nw + gap), ny, nw, nh, "");
    int row_top = ny + nh + 3 * gap, row_bot = bottom ? py - 3 * gap : h - pad - w * 60 / 1000, region = row_bot - row_top;
    int sr = w * 19 / 100 * size_pct / 100, ar = w * 95 / 1000 * size_pct / 100;
    if (sr > region * 40 / 100) sr = region * 40 / 100;
    if (ar > region * 17 / 100) ar = region * 17 / 100;
    int room = w - 2 * pad - 2 * nudge;
    while (sr > 8 && ar > 8 && 2 * sr + 2 * gap + DIAMOND_W(ar) > room) { sr = sr * 95 / 100; ar = ar * 95 / 100; }
    int block = 2 * sr > DIAMOND_W(ar) ? 2 * sr : DIAMOND_W(ar);
    int lo = row_bot - block / 2 - (bottom ? 0 : w * 70 / 1000);   /* Lowest: where #154 put them, low where the thumbs rest (#160: on the pills) */
    if (lo - block / 2 < row_top) lo = row_top + block / 2;
    int hi = row_top + block / 2;                      /* Highest: right under the strip */
    int mid = height_pos(L->height, lo, (lo + hi) / 2, hi);   /* #157 */
    stick_at(L, pad + nudge + sr, mid, sr);
    diamond(L, w - pad - nudge - DIAMOND_W(ar) / 2, mid, ar);
    L->unit = ar;
}

static void move_ctl(TouchLayout *L, int id, int dy) { L->c[id].y += dy; }
/* #157, landscape beside the picture: the stick (left column) and the buttons (right column) are laid
 * out at the bottom (Lowest), then lifted together by the height's share of the room both columns
 * have: the stick up to `ltop` (under the strip's grid), the buttons up to `rtop` (under the pills). */
static void lift_pillars(TouchLayout *L, int ltop, int rtop)
{
    static const int ACT[4] = { TC_SWORD, TC_MAGIC, TC_COMBO, TC_JUMP };
    int top = L->c[ACT[0]].y;
    for (int i = 1; i < 4; i++) if (L->c[ACT[i]].y < top) top = L->c[ACT[i]].y;
    int room = L->stick_cy - L->stick_r - ltop;
    if (top - rtop < room) room = top - rtop;
    if (room <= 0) return;
    int dy = L->stick_cy - height_pos(L->height, L->stick_cy, L->stick_cy - room / 2, L->stick_cy - room);
    L->stick_cy -= dy;
    move_ctl(L, TC_STICK, -dy);
    for (int i = 0; i < 4; i++) move_ctl(L, ACT[i], -dy);
}

/* Landscape beside the picture: gear + START over the strip's 4 x 3 grid and the stick in the
 * left column; MAP, ZOOM, FF over the diamond in the right one.  #160 touch.pills=bottom: the
 * pills at the foot of both columns instead, the grid at the top, the stick and the diamond on
 * the pills (and lifted from there by the height). */
static void build_pillars_modern(TouchLayout *L, int w, int h, int u)
{
    int m = u / 2, pl = L->cx, pr = w - L->cx - L->cw;
    int bw = u * 3 / 2, bh = u * 4 / 5, bg = u / 5;
    if (3 * bw + 2 * bg > pr - 2 * m) bw = (pr - 2 * m - 2 * bg) / 3;
    if (2 * bw + bg > pl - 2 * m) bw = (pl - 2 * m - bg) / 2;
    int bottom = L->pills == TOUCH_PILLS_BOTTOM;
    int py = bottom ? h - m - bh : m;                                /* the pills' row */
    int foot = bottom ? h - m - bh - bg : h - m;                     /* the stick and the diamond stand on this */
    int lx = (pl - (2 * bw + bg)) / 2;
    set_ctl(L, TC_GEAR,  TSH_RECT, lx, py, bw, bh, "");
    set_ctl(L, TC_ITEMS, TSH_RECT, lx + bw + bg, py, bw, bh, "");
    int rx = L->cx + L->cw + (pr - (3 * bw + 2 * bg)) / 2;
    set_ctl(L, TC_MAP,   TSH_RECT, rx, py, bw, bh, "");
    set_ctl(L, TC_SPEED, TSH_RECT, rx + bw + bg, py, bw, bh, "");
    set_ctl(L, TC_TURBO, TSH_RECT, rx + 2 * (bw + bg), py, bw, bh, "");
    int sr = u * 8 / 5;
    stick_at(L, pl / 2, foot - sr, sr);
    int cell = u * 95 / 100, mc = (pl - 2 * m) * 100 / 436;
    if (cell > mc) cell = mc;
    int y0 = bottom ? m : m + bh + 2 * bg, ybot = foot - 2 * sr - bg;   /* the grid sits between the pills (or the top) and the stick */
    int mh = (ybot - y0) * 100 / 324;                                /* 3 cells + 2 gaps of 12% */
    if (cell > mh) cell = mh;
    if (cell < 4) cell = 4;
    int g = cell * 12 / 100, x0 = (pl - (4 * cell + 3 * g)) / 2;
    for (int i = 0; i < TC_NSTRIP; i++)
        set_ctl(L, strip_id(i), TSH_RECT, x0 + (i % 4) * (cell + g), y0 + (i / 4) * (cell + g), cell, cell, "");
    int ar = u * 8 / 10;
    diamond(L, L->cx + L->cw + pr / 2, foot - DIAMOND_D(ar) - ar, ar);
    lift_pillars(L, y0 + 3 * cell + 2 * g + bg, bottom ? m : m + bh + bg);
}

/* Over the picture (no free space): stick bottom-left, diamond bottom-right, the strip along the
 * top and the five pills under it. */
static void build_overlay_modern(TouchLayout *L, int w, int h, int u)
{
    int m = u / 2;
    stick_at(L, m + u * 8 / 5, h - m - u * 8 / 5, u * 8 / 5);
    int ar = u * 9 / 10;
    diamond(L, w - m - DIAMOND_W(ar) / 2, h - m - DIAMOND_D(ar) - ar, ar);
    int aw = w - 2 * m;
    int cell = u * 95 / 100, maxcell = aw * 100 / (TC_NSTRIP * 100 + (TC_NSTRIP - 1) * 12);
    if (cell > maxcell) cell = maxcell;
    if (cell < 4) cell = 4;
    int g = cell * 12 / 100, sw = TC_NSTRIP * cell + (TC_NSTRIP - 1) * g;
    for (int i = 0; i < TC_NSTRIP; i++) set_ctl(L, strip_id(i), TSH_RECT, (w - sw) / 2 + i * (cell + g), u / 4, cell, cell, "");
    int bw = u * 3 / 2, bh = u * 4 / 5, bg = u / 5;
    if (5 * bw + 4 * bg > aw) bw = (aw - 4 * bg) / 5;
    int py = L->c[TC_ZOOM].y + L->c[TC_ZOOM].h + bg, px = (w - (5 * bw + 4 * bg)) / 2;
    static const int ORDER[5] = { TC_GEAR, TC_ITEMS, TC_MAP, TC_SPEED, TC_TURBO };
    for (int i = 0; i < 5; i++) set_ctl(L, ORDER[i], TSH_RECT, px + i * (bw + bg), py, bw, bh, "");
}

/* Portrait, the panel below the picture (TouchOverlayView.kt's arrangement and
 * proportions): the strip across the top of the panel, the pills at the very
 * bottom, stick and actions in the middle.  Sizes are fractions of the width:
 * stick r = 0.17w, actions r = 0.09w at 100%. */
static void build_below(TouchLayout *L, int w, int h, int size_pct)
{
    int top = L->cy + L->ch;
    int pad = w * 25 / 1000, gap = w * 12 / 1000, nudge = w * 30 / 1000;
    if (pad < 2) pad = 2;
    L->panel = 1; L->panel_y = top;
    /* the strip */
    int nw = (w - 2 * pad - gap * (TC_NSTRIP - 1)) / TC_NSTRIP;
    int nh = nw * 115 / 100, maxh = h * 45 / 1000;
    if (nh > maxh) nh = maxh;
    int ny = top + pad;
    for (int i = 0; i < TC_NSTRIP; i++) set_ctl(L, strip_id(i), TSH_RECT, pad + i * (nw + gap), ny, nw, nh, "");
    /* the pills: compact, spread across the width, clear of the gesture bar */
    int mw = (w - 2 * pad - gap * (TC_NPILLS - 1)) / TC_NPILLS;
    if (mw > w * 12 / 100) mw = w * 12 / 100;
    int mh = mw * 55 / 100;
    if (mh > maxh) mh = maxh;
    int my = h - pad - w * 25 / 1000 - mh;
    int step = (w - 2 * pad - mw) / (TC_NPILLS - 1);
    for (int i = 0; i < TC_NPILLS; i++) set_ctl(L, TC_PILL0 + i, TSH_RECT, pad + i * step, my, mw, mh, "");
    /* stick and actions between them */
    int row_top = ny + nh + 2 * gap, row_bot = my - 2 * gap, region = row_bot - row_top;
    int sr = w * 17 / 100 * size_pct / 100, ar = w * 9 / 100 * size_pct / 100;
    if (sr > region * 30 / 100) sr = region * 30 / 100;
    if (ar > region * 22 / 100) ar = region * 22 / 100;
    /* the two must not meet across the middle (the stick's wider grab zone may
     * reach under a button: touch_hit gives the button the touch) */
    int room = w - 2 * pad - 2 * nudge;
    while (sr > 8 && ar > 8 && 2 * sr + 2 * gap + CLUSTER_W(ar) > room) { sr = sr * 95 / 100; ar = ar * 95 / 100; }
    int block = 2 * sr > CLUSTER_H(ar) ? 2 * sr : CLUSTER_H(ar);
    int mid = (row_top + row_bot) / 2;
    if (mid < row_top + block / 2) mid = row_top + block / 2;
    mid -= nudge;
    if (mid - block / 2 < row_top) mid = row_top + block / 2;
    /* #157: Middle is where they always were; Lowest just above the pills, Highest just under the strip */
    mid = height_pos(L->height, row_bot - block / 2, mid, row_top + block / 2);
    stick_at(L, pad + nudge + sr, mid, sr);
    action_cluster(L, w - pad - nudge, mid + block / 2, ar);
    L->unit = ar;
}

/* Landscape beside the picture: the strip as a 4 x 3 grid at the top of the
 * left column and the stick under it; the pills as a 2 x 4 grid at the top of
 * the right column and the actions under them. */
static void build_pillars(TouchLayout *L, int w, int h, int u)
{
    int m = u / 2, pl = L->cx, pr = w - L->cx - L->cw;
    int cell = u * 95 / 100, mc = (pl - 2 * m) * 100 / 436;     /* 4 cells + 3 gaps of 12% */
    if (cell > mc) cell = mc;
    if (cell < 4) cell = 4;
    int g = cell * 12 / 100, x0 = (pl - (4 * cell + 3 * g)) / 2;
    for (int i = 0; i < TC_NSTRIP; i++)
        set_ctl(L, strip_id(i), TSH_RECT, x0 + (i % 4) * (cell + g), m + (i / 4) * (cell + g), cell, cell, "");
    int bw = u * 3 / 2, bh = u * 4 / 5, bg = u / 5;
    if (2 * bw + bg > pr - 2 * m) bw = (pr - 2 * m - bg) / 2;
    int mx = L->cx + L->cw + (pr - (2 * bw + bg)) / 2;
    for (int i = 0; i < TC_NPILLS; i++)
        set_ctl(L, TC_PILL0 + i, TSH_RECT, mx + (i % 2) * (bw + bg), m + (i / 2) * (bh + bg), bw, bh, "");
    int sr = u * 8 / 5;
    stick_at(L, (pl - 2 * sr) / 2 + sr, h - m - sr, sr);
    int ar = u * 8 / 10;
    action_cluster(L, L->cx + L->cw + (pr + CLUSTER_W(ar)) / 2, h - m, ar);
    lift_pillars(L, m + 3 * (cell + g) - g + bg, m + 4 * (bh + bg));
}

/* Over the picture (no free space): stick bottom-left, actions bottom-right,
 * the strip along the top and the pills under it. */
static void build_overlay(TouchLayout *L, int w, int h, int u)
{
    int m = u / 2;
    stick_at(L, m + u * 8 / 5, h - m - u * 8 / 5, u * 8 / 5);
    action_cluster(L, w - m, h - m, u * 9 / 10);
    int aw = w - 2 * m;
    int cell = u * 95 / 100, maxcell = aw * 100 / (TC_NSTRIP * 100 + (TC_NSTRIP - 1) * 12);
    if (cell > maxcell) cell = maxcell;
    if (cell < 4) cell = 4;
    int g = cell * 12 / 100, sw = TC_NSTRIP * cell + (TC_NSTRIP - 1) * g;
    for (int i = 0; i < TC_NSTRIP; i++) set_ctl(L, strip_id(i), TSH_RECT, (w - sw) / 2 + i * (cell + g), u / 4, cell, cell, "");
    int bw = u * 3 / 2, bh = u * 4 / 5, bg = u / 5;
    int pw = TC_NPILLS * bw + (TC_NPILLS - 1) * bg;
    if (pw > aw) { bw = (aw - (TC_NPILLS - 1) * bg) / TC_NPILLS; pw = TC_NPILLS * bw + (TC_NPILLS - 1) * bg; }
    int py = L->c[TC_ZOOM].y + L->c[TC_ZOOM].h + bg;
    for (int i = 0; i < TC_NPILLS; i++) set_ctl(L, TC_PILL0 + i, TSH_RECT, (w - pw) / 2 + i * (bw + bg), py, bw, bh, "");
}

static int meets(const TouchCtl *c, int x, int y, int w, int h)
{
    return c->x < x + w && x < c->x + c->w && c->y < y + h && y < c->y + c->h;
}

/* Every control inside the window, none touching another or the picture? */
static int layout_ok(const TouchLayout *L)
{
    for (int i = 0; i < TC_SPDDN; i++) {                 /* - SPEED + are regrouped cells (strip_dress) */
        const TouchCtl *a = &L->c[i];
        if (!touch_ctl_in_style(L->style, i)) continue;  /* #154: not in this look (no size) */
        if (a->w <= 0 || a->x < 0 || a->y < 0 || a->x + a->w > L->win_w || a->y + a->h > L->win_h) return 0;
        if (meets(a, L->cx, L->cy, L->cw, L->ch)) return 0;
        for (int j = i + 1; j < TC_SPDDN; j++) {
            const TouchCtl *b = &L->c[j];
            if (!touch_ctl_in_style(L->style, j) || !meets(a, b->x, b->y, b->w, b->h)) continue;
            if (L->style == TST_MODERN && a->shape == TSH_CIRCLE && b->shape == TSH_CIRCLE) {   /* #154: the diamond's boxes overlap, its discs do not */
                long dx = (a->x + a->w / 2) - (b->x + b->w / 2), dy = (a->y + a->h / 2) - (b->y + b->h / 2), rr = a->w / 2 + b->w / 2;
                if (dx * dx + dy * dy >= rr * rr) continue;
            }
            return 0;
        }
    }
    return 1;
}

static void reset(TouchLayout *L)
{
    for (int i = 0; i < TC_COUNT; i++) memset(&L->c[i], 0, sizeof L->c[i]);   /* L->style, L->height and L->pills stay */
    L->overlay = L->panel = 0; L->panel_y = 0;
}

void touch_layout_style(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch, int style)
{
    touch_layout_full(L, w, h, size_pct, cx, cy, cw, ch, style, TOUCH_HEIGHT_DEF);
}

void touch_layout_full(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch, int style, int height)
{
    touch_layout_pills(L, w, h, size_pct, cx, cy, cw, ch, style, height, TOUCH_PILLS_TOP);
}

void touch_layout_pills(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch, int style, int height, int pills)
{
    memset(L, 0, sizeof *L);
    L->style = style == TST_MODERN ? TST_MODERN : TST_CLASSIC;
    L->height = clampi(height, 0, TOUCH_HEIGHT_LEVELS - 1);
    L->pills = pills == TOUCH_PILLS_BOTTOM ? TOUCH_PILLS_BOTTOM : TOUCH_PILLS_TOP;
    const int mod = L->style == TST_MODERN;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    size_pct = clampi(size_pct, TOUCH_SIZE_MIN, TOUCH_SIZE_MAX);
    L->win_w = w; L->win_h = h; L->portrait = h > w;
    L->cx = cx; L->cy = cy; L->cw = cw < 0 ? 0 : cw; L->ch = ch < 0 ? 0 : ch;
    int mn = w < h ? w : h;
    int u = mn * size_pct / 1000;                 /* 10% of the short side at 100 */
    if (u < 8) u = 8;

    int done = 0;
    if (L->cw > 0 && L->ch > 0) {
        if (L->portrait) {
            if (mod) build_below_modern(L, w, h, size_pct); else build_below(L, w, h, size_pct);
            done = layout_ok(L);
        } else {
            /* pillar columns: the action cluster needs ~5.3 units; shrink the
             * unit to fit, but not below 70% of what was asked */
            int pw = L->cx < w - L->cx - L->cw ? L->cx : w - L->cx - L->cw;
            int ue = pw * 100 / 530;
            if (ue > u) ue = u;
            if (ue >= 8 && ue * 10 >= u * 7) {
                L->unit = ue;
                if (mod) build_pillars_modern(L, w, h, ue); else build_pillars(L, w, h, ue);
                done = layout_ok(L);
            }
        }
    }
    if (!done) {
        reset(L);
        L->unit = u;
        if (mod) build_overlay_modern(L, w, h, u); else build_overlay(L, w, h, u);
        L->overlay = 1;
    }
    labels(L);
    for (int i = 0; i < TC_COUNT; i++)
        L->c[i].over = meets(&L->c[i], L->cx, L->cy, L->cw, L->ch);
}

void touch_layout_in(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch)
{
    touch_layout_style(L, w, h, size_pct, cx, cy, cw, ch, TST_CLASSIC);
}

void touch_layout(TouchLayout *L, int w, int h, int size_pct)
{
    touch_layout_in(L, w, h, size_pct, 0, 0, w, h);     /* the picture fills the window */
}

int touch_to_frame(const TouchLayout *L, int x, int y, int fw, int fh, int *fx, int *fy)
{
    if (L->cw <= 0 || L->ch <= 0 || x < L->cx || y < L->cy || x >= L->cx + L->cw || y >= L->cy + L->ch) return 0;
    if (fx) *fx = (int)((long long)(x - L->cx) * fw / L->cw);
    if (fy) *fy = (int)((long long)(y - L->cy) * fh / L->ch);
    return 1;
}

int touch_hit(const TouchLayout *L, int x, int y)
{
    /* the stick's zone is generous, 1.4x its ring, but a control it reaches over wins */
    long dx = x - L->stick_cx, dy = y - L->stick_cy, zr = L->stick_r * 7 / 5, sr = L->stick_r;
    if (dx * dx + dy * dy <= sr * sr) return TC_STICK;
    for (int i = TC_SWORD; i < TC_COUNT; i++) {
        const TouchCtl *c = &L->c[i];
        if (c->w <= 0) continue;                 /* not shown (the strip's regrouped cells, #145) */
        if (c->shape == TSH_CIRCLE) {
            long cx = c->x + c->w / 2, cy = c->y + c->h / 2, r = c->w / 2;
            long ex = x - cx, ey = y - cy;
            if (ex * ex + ey * ey <= r * r) return i;
        } else if (x >= c->x && x < c->x + c->w && y >= c->y && y < c->y + c->h) return i;
    }
    if (dx * dx + dy * dy <= zr * zr) return TC_STICK;
    return TC_NONE;
}

int touch_stick_dirs(int dx, int dy, int r)
{
    long dead = r / 4;
    if ((long)dx * dx + (long)dy * dy <= dead * dead) return 0;
    long ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int d = 0;
    /* tan(22.5 deg) ~ 0.414 = 12/29: an axis is on when it is more than that
     * fraction of the other, which gives eight equal sectors */
    if (ax * 29 > ay * 12) d |= dx < 0 ? DIR_LEFT : DIR_RIGHT;
    if (ay * 29 > ax * 12) d |= dy < 0 ? DIR_UP : DIR_DOWN;
    return d;
}

int touch_mode_by_name(const char *s)
{
    if (!s) return -1;
    if (!strcmp(s, "auto")) return TOUCH_AUTO;
    if (!strcmp(s, "on") || !strcmp(s, "1") || !strcmp(s, "true")) return TOUCH_ON;
    if (!strcmp(s, "off") || !strcmp(s, "0") || !strcmp(s, "false")) return TOUCH_OFF;
    return -1;
}

/* ---------------------------------------------------------------- state */
void touch_init(Touch *t, int mode, int size_pct, int opacity_pct)
{
    memset(t, 0, sizeof *t);
    t->mode = mode;
    t->size = size_pct < 0 ? TOUCH_DEF_SIZE : clampi(size_pct, TOUCH_SIZE_MIN, TOUCH_SIZE_MAX);
    t->opacity = opacity_pct < 0 ? TOUCH_DEF_OPACITY : clampi(opacity_pct, TOUCH_OPACITY_MIN, TOUCH_OPACITY_MAX);
    t->visible = mode == TOUCH_ON;
    t->speed_digit = 6;
    t->height = TOUCH_HEIGHT_DEF;
    touch_layout(&t->L, 640, 480, t->size);
}

/* Modern UI (#145): regroup the strip's cells (Z = cell 0, the digits 1..11).  In one row (portrait,
 * overlay): - takes cells 0..2, the speed 3..8, + 9..11; Y alone 0..5 and N 6..11.  In the
 * landscape 4 x 3 grid: the speed the first row, - and + the second; Y the first row, N the second.
 * A cell nothing is using gets no size, so it is neither drawn nor hit. */
static TouchCtl *cell(TouchLayout *L, int i) { return &L->c[strip_id(i)]; }
static TouchCtl span(TouchLayout *L, int i0, int i1)
{
    TouchCtl c = *cell(L, i0);
    const TouchCtl *b = cell(L, i1);
    c.shape = TSH_RECT; c.w = b->x + b->w - c.x; c.h = b->y + b->h - c.y;
    c.label[0] = c.sub[0] = 0; c.icon = TI_NONE;
    return c;
}
static void strip_dress(Touch *t)
{
    TouchLayout *L = &t->L;
    for (int id = TC_SPDDN; id <= TC_SPDUP; id++) memset(&L->c[id], 0, sizeof L->c[id]);
    if (!t->modern || L->c[TC_ZOOM].w <= 0) return;
    strncpy(L->c[TC_SPEED].label, "ZOOM", sizeof L->c[0].label - 1);   /* the zoom's way in, now Z is gone */
    const int speed_cells = t->style != TST_MODERN || t->speed_strip;   /* #154: the modern look shows the speed only when asked */
    int row = cell(L, 4)->y == cell(L, 0)->y;
    TouchCtl dn = span(L, row ? 0 : 4, row ? 2 : 5), val = span(L, row ? 3 : 0, row ? 8 : 3), up = span(L, row ? 9 : 6, row ? 11 : 7);
    TouchCtl y = span(L, 0, row ? 5 : 3), n = span(L, row ? 6 : 4, row ? 11 : 7);
    TouchCtl ya = span(L, 10, 10), nb = span(L, 11, 11);
    TouchCtl nw = span(L, 0, row ? 11 : 7);
    int keys = t->keys;
    for (int i = 0; i < TC_NSTRIP; i++)
        if (!(keys & TK_DIGITS) || i == 0 || i >= 10) cell(L, i)->w = cell(L, i)->h = 0;   /* Z always; the digits unless asked */
    if (keys == TK_NEW) {                        /* #152: the sage's NEW name, one wide key */
        nw.over = L->c[TC_ZOOM].over;
        strcpy(nw.label, "NEW");
        L->c[TC_KEY0 + 9] = nw;
    } else if (keys == TK_YN) {                         /* Y / N alone: two big keys */
        y.over = n.over = L->c[TC_ZOOM].over;
        strcpy(y.label, "Y"); strcpy(n.label, "N");
        L->c[TC_KEY0 + 9] = y; L->c[TC_KEY0 + 10] = n;
    } else if (keys & TK_YN) {                   /* with the digits: in their own cells */
        TouchCtl *a = cell(L, 10), *b = cell(L, 11);
        ya.over = nb.over = L->c[TC_ZOOM].over;
        strcpy(ya.label, "Y"); strcpy(nb.label, "N");
        *a = ya; *b = nb;
    } else if (!keys && !t->dialog && speed_cells) {   /* normal play: the speed */
        dn.over = val.over = up.over = L->c[TC_ZOOM].over;
        strcpy(dn.label, "-"); strcpy(up.label, "+");
        int d = t->speed_digit < 0 ? 0 : t->speed_digit > 9 ? 9 : t->speed_digit;
        memcpy(val.label, "SPEED 0", 8);
        val.label[6] = (char)('0' + d);
        L->c[TC_SPDDN] = dn; L->c[TC_SPDVAL] = val; L->c[TC_SPDUP] = up;
    }
}

static void relabel(Touch *t)
{
    strip_dress(t);
    TouchCtl *c = t->L.c;
    const int lb = sizeof c[0].label - 1;
    if (!t->dialog) {
        if (t->labels == TL_PICKBACK) {          /* #152: the sage's name box */
            strncpy(c[TC_SWORD].label, "PICK", lb); strncpy(c[TC_MAGIC].label, "BACK", lb);
            if (c[TC_ITEMS].w > 0) strncpy(c[TC_ITEMS].label, "OK", lb);
            if (t->mctl) c[TC_JUMP].label[0] = 0;     /* #154: JUMP does nothing in the name box */
        } else if (t->mctl && t->town) strncpy(c[TC_JUMP].label, "OK", lb);   /* #154: a town has no jump: A is OK */
        return;
    }
    for (int i = 0; i < TC_COUNT; i++) c[i].badge = 0;   /* #154: a dialog's buttons are touch words, not pad letters */
    static const struct { int id; const char *s; } d[] = {
        { TC_ESC, "CANCEL" }, { TC_ITEMS, "OK" }, { TC_SWORD, "PICK" }, { TC_MAGIC, "DEL" }, { TC_COMBO, "" }, { TC_JUMP, "" } };
    for (unsigned i = 0; i < sizeof d / sizeof d[0]; i++) {
        strncpy(c[d[i].id].label, d[i].s, lb);
    }
    c[TC_COMBO].icon = TI_NONE;
    c[TC_COMBO].sub[0] = 0;
    if (t->labels == TL_YESNO) { strncpy(c[TC_SWORD].label, "YES", lb); strncpy(c[TC_MAGIC].label, "NO", lb); }
    else if (t->labels == TL_OKBACK) { strncpy(c[TC_SWORD].label, "OK", lb); strncpy(c[TC_MAGIC].label, "BACK", lb); }
}

void touch_resize(Touch *t, int w, int h)
{
    if (w == t->L.win_w && h == t->L.win_h) return;
    touch_layout_pills(&t->L, w, h, t->size, 0, 0, w, h, t->style, t->height, t->pills);
    relabel(t);
}

void touch_set_content(Touch *t, int w, int h, int cx, int cy, int cw, int ch)
{
    const TouchLayout *L = &t->L;
    if (w == L->win_w && h == L->win_h && cx == L->cx && cy == L->cy && cw == L->cw && ch == L->ch) return;
    touch_layout_pills(&t->L, w, h, t->size, cx, cy, cw, ch, t->style, t->height, t->pills);
    relabel(t);
}

void touch_set_dialog(Touch *t, int on)
{
    on = on != 0;
    if (on == t->dialog) return;
    t->dialog = on;
    const TouchLayout *L = &t->L;
    touch_layout_pills(&t->L, L->win_w, L->win_h, t->size, L->cx, L->cy, L->cw, L->ch, t->style, t->height, t->pills);   /* restores the labels */
    relabel(t);
}

void touch_set_zoom_lit(Touch *t, int on) { t->zoom_lit = on != 0; }

static void relayout(Touch *t)                  /* the cells back in place, then regrouped */
{
    const TouchLayout *L = &t->L;
    touch_layout_pills(&t->L, L->win_w, L->win_h, t->size, L->cx, L->cy, L->cw, L->ch, t->style, t->height, t->pills);
    relabel(t);
}
static void restyle(Touch *t) { t->style = (t->modern || t->mctl) ? TST_MODERN : TST_CLASSIC; }
void touch_set_modern(Touch *t, int on)
{
    on = on != 0;
    if (on == t->modern) return;
    t->modern = on;
    restyle(t);
    relayout(t);
}
void touch_set_controls(Touch *t, int on)
{
    on = on != 0;
    if (on == t->mctl) return;
    t->mctl = on;
    restyle(t);
    t->latch_jump = 0;
    relayout(t);
}
void touch_set_speed_strip(Touch *t, int on)
{
    on = on != 0;
    if (on == t->speed_strip) return;
    t->speed_strip = on;
    relayout(t);
}
void touch_set_town(Touch *t, int on)
{
    on = on != 0;
    if (on == t->town) return;
    t->town = on;
    relayout(t);
}
void touch_set_keys(Touch *t, int keys)
{
    keys &= TK_DIGITS | TK_YN | TK_NEW;
    if (keys == t->keys) return;
    t->keys = keys;
    if (t->modern) relayout(t);
}
void touch_set_labels(Touch *t, int style)
{
    if (style < TL_CLASSIC || style > TL_PICKBACK) style = TL_CLASSIC;
    if (style == t->labels) return;
    t->labels = style;
    relayout(t);                                /* the labels back as laid out, then this style's */
}
void touch_set_speed(Touch *t, int digit)
{
    if (digit == t->speed_digit) return;
    t->speed_digit = digit;
    if (t->modern) relayout(t);                 /* strip_dress works on the cells as laid out */
}

int touch_visible(const Touch *t) { return t->visible && t->mode != TOUCH_OFF; }

static void forget(Touch *t) { t->latch_btns = t->latch_dirs = t->latch_stick = t->stick_now = 0; t->latch_sword = t->latch_combo = t->latch_jump = 0; }
static void release_all(Touch *t) { memset(t->f, 0, sizeof t->f); forget(t); }
void touch_release(Touch *t) { release_all(t); }

/* #139: the in-game menu's Controls rows.  The mode applies at once (On shows the
 * overlay, Off hides it, Auto keeps what is shown until the next keyboard use);
 * size re-lays the controls out round the same picture. */
void touch_set_mode(Touch *t, int mode)
{
    if (mode < TOUCH_AUTO || mode > TOUCH_OFF || mode == t->mode) return;
    t->mode = mode;
    if (mode == TOUCH_ON) t->visible = 1;
    if (mode == TOUCH_OFF) { t->visible = 0; release_all(t); }
}
void touch_set_size(Touch *t, int size_pct)
{
    t->size = clampi(size_pct, TOUCH_SIZE_MIN, TOUCH_SIZE_MAX);
    const TouchLayout *L = &t->L;
    touch_layout_pills(&t->L, L->win_w, L->win_h, t->size, L->cx, L->cy, L->cw, L->ch, t->style, t->height, t->pills);
    relabel(t);
}
void touch_set_height(Touch *t, int level)
{
    t->height = clampi(level, 0, TOUCH_HEIGHT_LEVELS - 1);
    const TouchLayout *L = &t->L;
    touch_layout_pills(&t->L, L->win_w, L->win_h, t->size, L->cx, L->cy, L->cw, L->ch, t->style, t->height, t->pills);
    relabel(t);
}
void touch_set_pills(Touch *t, int where)
{
    t->pills = where == TOUCH_PILLS_BOTTOM ? TOUCH_PILLS_BOTTOM : TOUCH_PILLS_TOP;
    const TouchLayout *L = &t->L;
    touch_layout_pills(&t->L, L->win_w, L->win_h, t->size, L->cx, L->cy, L->cw, L->ch, t->style, t->height, t->pills);
    relabel(t);
}
const char *touch_pills_name(int where) { return where == TOUCH_PILLS_BOTTOM ? "bottom" : "top"; }
int touch_pills_by_name(const char *s)
{
    if (!s) return -1;
    if (!strcmp(s, "top")) return TOUCH_PILLS_TOP;
    if (!strcmp(s, "bottom")) return TOUCH_PILLS_BOTTOM;
    return -1;
}
static const char *const HEIGHT_NAME[TOUCH_HEIGHT_LEVELS] = { "lowest", "low", "middle", "high", "highest" };
const char *touch_height_name(int level) { return HEIGHT_NAME[clampi(level, 0, TOUCH_HEIGHT_LEVELS - 1)]; }
int touch_height_by_name(const char *s)
{
    if (!s) return -1;
    for (int i = 0; i < TOUCH_HEIGHT_LEVELS; i++) if (!strcmp(s, HEIGHT_NAME[i])) return i;
    if (s[0] >= '0' && s[0] < '0' + TOUCH_HEIGHT_LEVELS && !s[1]) return s[0] - '0';
    return -1;
}
void touch_set_opacity(Touch *t, int opacity_pct) { t->opacity = clampi(opacity_pct, TOUCH_OPACITY_MIN, TOUCH_OPACITY_MAX); }
const char *touch_mode_name(int mode) { return mode == TOUCH_ON ? "on" : mode == TOUCH_OFF ? "off" : "auto"; }

static TouchFinger *find(Touch *t, long long id)
{
    for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
        if (t->f[i].active && t->f[i].id == id) return &t->f[i];
    return NULL;
}

static void push(Touch *t, int kind, char ch)
{
    if (t->nev < TOUCH_EVQ) { memset(&t->ev[t->nev], 0, sizeof t->ev[0]); t->ev[t->nev].kind = kind; t->ev[t->nev].ch = ch; t->nev++; }
}

/* #143: a stick finger moved (or came down / lifted): remember the directions it newly pushes */
static void stick_note(Touch *t, const TouchFinger *f)
{
    uint8_t d = (f && f->active) ? (uint8_t)touch_stick_dirs(f->x - t->L.stick_cx, f->y - t->L.stick_cy, t->L.stick_r) : 0;
    t->latch_stick |= (uint8_t)(d & ~t->stick_now);
    t->stick_now = d;
}

void touch_finger_down(Touch *t, long long id, int x, int y)
{
    if (t->mode == TOUCH_OFF) return;
    if (t->mode == TOUCH_AUTO && !t->visible) t->visible = 1;   /* the first touch shows it */
    TouchFinger *f = find(t, id);
    if (!f) {
        for (int i = 0; i < TOUCH_MAX_FINGERS; i++) if (!t->f[i].active) { f = &t->f[i]; break; }
        if (!f) return;
    }
    f->active = 1; f->id = id; f->x = x; f->y = y;
    f->ctl = touch_hit(&t->L, x, y);
    if (f->ctl != TC_NONE) t->presses++;
    switch (f->ctl) {                        /* #143: latched until the next step's touch_take */
    case TC_STICK: stick_note(t, f); break;
    case TC_SWORD: t->latch_btns |= 1; t->latch_sword = 1; break;
    case TC_MAGIC: t->latch_btns |= 2; break;
    case TC_JUMP:  if (t->mctl) t->latch_jump = 1; else t->latch_dirs |= DIR_UP; break;   /* #154: its own input */
    case TC_COMBO: t->latch_dirs |= DIR_UP | DIR_DOWN; t->latch_combo = 1; break;
    default: break;
    }
    switch (f->ctl) {
    case TC_ESC:   push(t, TEV_ESC, 0); break;
    case TC_GEAR:  push(t, TEV_MENU, 0); break;
    case TC_MAP:   push(t, TEV_MAP, 0); break;
    case TC_SPEED: push(t, (t->modern || t->style == TST_MODERN) ? TEV_ZOOM : TEV_SPEED, 0); break;   /* Modern UI / the modern look: the ZOOM pill */
    case TC_SPDDN: push(t, TEV_SPEED_DN, 0); break;
    case TC_SPDUP: push(t, TEV_SPEED_UP, 0); break;
    case TC_SPDVAL: break;                                                 /* the number: a readout */
    case TC_ZOOM:  push(t, TEV_ZOOM, 0); break;
    case TC_ITEMS: push(t, TEV_ITEMS, 0); break;
    case TC_QSAVE: push(t, TEV_QSAVE, 0); break;
    case TC_QLOAD: push(t, TEV_QLOAD, 0); break;
    case TC_NONE:
        push(t, TEV_TAP, 0);
        if (t->nev) { t->ev[t->nev - 1].x = x; t->ev[t->nev - 1].y = y; }
        break;
    default:
        if (f->ctl == TC_KEY0 + 9 && t->modern && t->keys == TK_NEW) push(t, TEV_NEWNAME, 0);   /* #152: NEW, not an 'N' */
        else if (f->ctl >= TC_KEY0 && f->ctl < TC_KEY0 + TC_NKEYS) push(t, TEV_CHAR, t->L.c[f->ctl].label[0]);
        break;
    }
}

void touch_finger_move(Touch *t, long long id, int x, int y)
{
    TouchFinger *f = find(t, id);
    if (f) { f->x = x; f->y = y; if (f->ctl == TC_STICK) stick_note(t, f); }   /* the binding never changes */
}

void touch_finger_up(Touch *t, long long id)
{
    TouchFinger *f = find(t, id);
    if (f) { f->active = 0; if (f->ctl == TC_STICK) stick_note(t, NULL); }
}

void touch_note_other_input(Touch *t)
{
    if (t->mode != TOUCH_AUTO || !t->visible) return;
    t->visible = 0;
    release_all(t);
}

int touch_ctl_down(const Touch *t, int ctl)
{
    for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
        if (t->f[i].active && t->f[i].ctl == ctl) return 1;
    return 0;
}

static const TouchFinger *stick_finger(const Touch *t)
{
    for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
        if (t->f[i].active && t->f[i].ctl == TC_STICK) return &t->f[i];
    return NULL;
}

uint8_t touch_dirs(const Touch *t)
{
    if (!touch_visible(t)) return 0;
    uint8_t d = 0;
    const TouchFinger *s = stick_finger(t);
    if (s) d |= (uint8_t)touch_stick_dirs(s->x - t->L.stick_cx, s->y - t->L.stick_cy, t->L.stick_r);
    if (touch_ctl_down(t, TC_COMBO)) d |= DIR_UP | DIR_DOWN;
    if (touch_ctl_down(t, TC_JUMP) && !t->mctl) d |= DIR_UP;   /* #154: under Modern controls JUMP is not Up */
    return d;
}

int touch_jump_held(const Touch *t) { return touch_visible(t) && t->mctl && touch_ctl_down(t, TC_JUMP); }

int touch_combo_held(const Touch *t) { return touch_visible(t) && touch_ctl_down(t, TC_COMBO); }

uint8_t touch_buttons(const Touch *t)
{
    if (!touch_visible(t)) return 0;
    uint8_t b = 0;
    if (touch_ctl_down(t, TC_SWORD)) b |= 1;
    if (touch_ctl_down(t, TC_MAGIC)) b |= 2;
    return b;
}

void touch_take(Touch *t, TouchSample *s)
{
    if (s) {
        memset(s, 0, sizeof *s);
        if (touch_visible(t)) {
            const TouchFinger *st = stick_finger(t);
            uint8_t stick = st ? (uint8_t)touch_stick_dirs(st->x - t->L.stick_cx, st->y - t->L.stick_cy, t->L.stick_r) : 0;
            s->dirs    = (uint8_t)(touch_dirs(t) | t->latch_dirs | (stick ? 0 : t->latch_stick));
            s->buttons = (uint8_t)(touch_buttons(t) | t->latch_btns);
            s->sword   = touch_sword_held(t) || t->latch_sword;
            s->combo   = touch_combo_held(t) || t->latch_combo;
            s->jump    = touch_jump_held(t) || (t->mctl && t->latch_jump);
        }
    }
    uint8_t now = t->stick_now;
    forget(t);
    t->stick_now = now;                      /* the level stays: only a new push after this take latches */
}

int touch_sword_held(const Touch *t) { return touch_visible(t) && touch_ctl_down(t, TC_SWORD); }
int touch_turbo_held(const Touch *t) { return touch_visible(t) && touch_ctl_down(t, TC_TURBO); }
int touch_menu_held(const Touch *t) { return touch_visible(t) && touch_ctl_down(t, TC_ITEMS); }

void touch_knob(const Touch *t, int *x, int *y)
{
    int kx = t->L.stick_cx, ky = t->L.stick_cy;
    const TouchFinger *s = stick_finger(t);
    if (s) {
        long dx = s->x - kx, dy = s->y - ky, r = t->L.stick_r;
        long d2 = dx * dx + dy * dy;
        if (d2 > r * r) {            /* clamp onto the ring: d = floor(sqrt(d2)) by bisection */
            long lo = 0, hi = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            while (lo < hi) { long mid = (lo + hi + 1) / 2; if (mid * mid <= d2) lo = mid; else hi = mid - 1; }
            dx = dx * r / lo; dy = dy * r / lo;
        }
        kx += (int)dx; ky += (int)dy;
    }
    *x = kx; *y = ky;
}

void touch_invalidate(Touch *t) { t->cache_sig[19] = -1; }   /* signature()'s last slot is always 0 */

int touch_next_event(Touch *t, TouchEvent *e)
{
    if (t->nev == 0) return 0;
    *e = t->ev[0];
    memmove(t->ev, t->ev + 1, (size_t)(t->nev - 1) * sizeof t->ev[0]);
    t->nev--;
    return 1;
}

#ifdef HAVE_SDL
/* ---------------------------------------------------------------- SDL side */
int touch_handle_sdl(Touch *t, const SDL_Event *e, int out_w, int out_h)
{
    switch (e->type) {
    case SDL_FINGERDOWN:
        touch_resize(t, out_w, out_h);
        touch_finger_down(t, (long long)e->tfinger.fingerId, (int)(e->tfinger.x * (float)out_w), (int)(e->tfinger.y * (float)out_h));
        return 1;
    case SDL_FINGERMOTION:
        touch_finger_move(t, (long long)e->tfinger.fingerId, (int)(e->tfinger.x * (float)out_w), (int)(e->tfinger.y * (float)out_h));
        return 1;
    case SDL_FINGERUP:
        touch_finger_up(t, (long long)e->tfinger.fingerId);
        return 1;
    default: return 0;
    }
}

/* ---------------------------------------------------------------- drawing */
#include "menufont.h"
typedef struct { Uint8 r, g, b; } Rgb;
/* the shipped apps' palette (zeliard-wasm css/app.css, TouchOverlayView.kt) */
static const Rgb PANEL = { 0x08, 0x10, 0x20 }, BTN = { 0x18, 0x30, 0x4f }, EDGE = { 0x2a, 0x3f, 0x63 },
                 WELL = { 0x0a, 0x14, 0x26 }, GOLD = { 0xe8, 0xb8, 0x4b }, CRIMSON = { 0xd6, 0x45, 0x3f },
                 TEAL = { 0x54, 0xc8, 0xe0 }, GREEN = { 0x6e, 0xe0, 0xa0 }, GREEN_BG = { 0x14, 0x3a, 0x2f },
                 GREEN_INK = { 0x06, 0x20, 0x0f }, TEXT = { 0xe9, 0xee, 0xf7 }, INK = { 0x14, 0x11, 0x0a },
                 WHITE = { 0xff, 0xff, 0xff };

static void col(SDL_Renderer *r, Rgb c) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255); }
static Rgb dark(Rgb c) { Rgb d = { (Uint8)(c.r * 6 / 10), (Uint8)(c.g * 6 / 10), (Uint8)(c.b * 6 / 10) }; return d; }

static void fill_rect(SDL_Renderer *r, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    SDL_Rect q = { x, y, w, h };
    SDL_RenderFillRect(r, &q);
}

static void disc(SDL_Renderer *r, int cx, int cy, int rad)
{
    for (int dy = -rad; dy <= rad; dy++) {
        int ox = 0;
        while ((ox + 1) * (ox + 1) + dy * dy <= rad * rad) ox++;
        fill_rect(r, cx - ox, cy + dy, 2 * ox + 1, 1);
    }
}
/* a filled rectangle with corners of radius rad */
static void rrect(SDL_Renderer *r, int x, int y, int w, int h, int rad)
{
    if (rad * 2 > h) rad = h / 2;
    if (rad * 2 > w) rad = w / 2;
    for (int dy = 0; dy < h; dy++) {
        int inset = 0, ry = dy < rad ? rad - dy : dy >= h - rad ? dy - (h - rad - 1) : 0;
        if (ry > 0) { int ox = 0; while ((ox + 1) * (ox + 1) + ry * ry <= rad * rad) ox++; inset = rad - ox; }
        fill_rect(r, x + inset, y + dy, w - 2 * inset, 1);
    }
}
/* a filled triangle pointing right (dir 1), left (-1), up (2) or down (-2), centred on (cx, cy), half-height hh */
static void tri(SDL_Renderer *r, int cx, int cy, int hh, int dir)
{
    for (int i = -hh; i <= hh; i++) {
        int len = hh - (i < 0 ? -i : i);
        if (dir == 1 || dir == -1) fill_rect(r, dir == 1 ? cx - hh / 2 : cx + hh / 2 - len, cy + i, len + 1, 1);
        else fill_rect(r, cx + i, dir == 2 ? cy + hh / 2 - len : cy - hh / 2, 1, len + 1);
    }
}

/* text in the menu font, centred on (cx, cy), at the biggest integer scale that fits */
static void text(SDL_Renderer *r, const char *s, int cx, int cy, int maxw, int maxh)
{
    if (!s || !*s) return;
    int sc = 1;
    while (menufont_text_width(s, sc + 1) <= maxw && MENUFONT_H * (sc + 1) <= maxh) sc++;
    int x = cx - menufont_text_width(s, sc) / 2, y = cy - (MENUFONT_ASCENT - 1) * sc / 2 - sc;
    SDL_Rect q[MENUFONT_W * MENUFONT_H];
    for (const char *p = s; *p; p++, x += MENUFONT_W * sc) {
        const uint8_t *gl = menufont_glyph(*p);
        int n = 0;
        for (int row = 0; row < MENUFONT_H; row++)
            for (int c = 0; c < MENUFONT_W; c++)
                if (gl[row] & (0x80 >> c)) { SDL_Rect e = { x + c * sc, y + row * sc, sc, sc }; q[n++] = e; }
        if (n) SDL_RenderFillRects(r, q, n);
    }
}

static void gear(SDL_Renderer *r, int cx, int cy, int rad, Rgb fg, Rgb bg)
{
    col(r, fg);
    int tw = rad * 2 / 5 > 2 ? rad * 2 / 5 : 2;
    /* eight teeth: four square, four on the diagonals as small discs */
    fill_rect(r, cx - tw / 2, cy - rad, tw, 2 * rad);
    fill_rect(r, cx - rad, cy - tw / 2, 2 * rad, tw);
    int d = rad * 7 / 10;
    disc(r, cx - d, cy - d, tw * 6 / 10); disc(r, cx + d, cy - d, tw * 6 / 10);
    disc(r, cx - d, cy + d, tw * 6 / 10); disc(r, cx + d, cy + d, tw * 6 / 10);
    disc(r, cx, cy, rad * 3 / 4);
    col(r, bg);
    disc(r, cx, cy, rad * 3 / 10);
}

static void ctl_colours(const Touch *t, int id, Rgb *fill, Rgb *ink)
{
    *fill = BTN; *ink = TEXT;
    switch (id) {
    case TC_SWORD: *fill = CRIMSON; *ink = WHITE; break;
    case TC_MAGIC: *fill = TEAL; *ink = INK; break;
    case TC_COMBO: *fill = GOLD; *ink = INK; break;
    case TC_JUMP:  *fill = GREEN; *ink = GREEN_INK; break;
    case TC_QSAVE: case TC_QLOAD: *fill = GREEN_BG; *ink = GREEN; break;
    case TC_ZOOM:  if (t->zoom_lit) { *fill = GREEN; *ink = GREEN_INK; } else { *fill = GREEN_BG; *ink = GREEN; } break;
    case TC_MAP:   *ink = TEAL; break;
    case TC_SPEED:
        if (t->modern || t->style == TST_MODERN) { if (t->zoom_lit) { *fill = GREEN; *ink = GREEN_INK; } else { *fill = GREEN_BG; *ink = GREEN; } }   /* ZOOM, as Z was */
        else *ink = GOLD;
        break;
    case TC_TURBO: case TC_SPDDN: case TC_SPDUP: *ink = GOLD; break;
    case TC_SPDVAL: *fill = WELL; break;
    default:
        if (id == TC_KEY0 + 9 || id == TC_KEY0 + 10) *ink = GOLD;   /* Y, N */
        break;
    }
}

static void draw_controls(Touch *t, SDL_Renderer *ren, int ox, int oy)
{
    const TouchLayout *L = &t->L;
    int bw = L->win_w / 400 > 2 ? L->win_w / 400 : 2;      /* the border */
    if (L->unit / 30 > bw) bw = L->unit / 30;
    if (L->panel) { col(ren, PANEL); fill_rect(ren, 0, L->panel_y - oy, L->win_w, L->win_h - L->panel_y); }

    /* the stick: a dark well with a border, a teal knob */
    int scx = L->stick_cx - ox, scy = L->stick_cy - oy, sr = L->stick_r;
    col(ren, EDGE); disc(ren, scx, scy, sr);
    col(ren, WELL); disc(ren, scx, scy, sr - bw);
    int kx, ky;
    touch_knob(t, &kx, &ky);
    /* the knob travels 0.72 of the ring, as on the shipped apps */
    kx = L->stick_cx + (kx - L->stick_cx) * 72 / 100 - ox; ky = L->stick_cy + (ky - L->stick_cy) * 72 / 100 - oy;
    Rgb knob = TEAL;
    if (!touch_ctl_down(t, TC_STICK)) knob = (Rgb){ 0x4a, 0xb0, 0xc6 };
    col(ren, EDGE); disc(ren, kx, ky, sr * 42 / 100 + bw);
    col(ren, knob); disc(ren, kx, ky, sr * 42 / 100);

    for (int i = TC_SWORD; i < TC_COUNT; i++) {
        const TouchCtl *c = &L->c[i];
        if (c->w <= 0) continue;
        Rgb fill, ink;
        ctl_colours(t, i, &fill, &ink);
        if (touch_ctl_down(t, i)) fill = dark(fill);
        int x = c->x - ox, y = c->y - oy, cx = x + c->w / 2, cy = y + c->h / 2;
        if (c->shape == TSH_CIRCLE) {
            int rad = c->w / 2;
            col(ren, EDGE); disc(ren, cx, cy, rad);
            col(ren, fill); disc(ren, cx, cy, rad - bw);
        } else {
            int rad = c->h * 3 / 10;
            col(ren, EDGE); rrect(ren, x, y, c->w, c->h, rad);
            col(ren, fill); rrect(ren, x + bw, y + bw, c->w - 2 * bw, c->h - 2 * bw, rad > bw ? rad - bw : 0);
        }
        int lw = c->shape == TSH_CIRCLE ? c->w * 72 / 100 : c->w * 80 / 100;
        int lh = c->shape == TSH_CIRCLE ? c->h * 22 / 100 : c->h * 55 / 100;
        col(ren, ink);
        switch (c->icon) {
        case TI_GEAR: gear(ren, cx, cy, c->h * 30 / 100, ink, fill); break;
        case TI_FF: {
            int hh = c->h * 16 / 100 > 2 ? c->h * 16 / 100 : 2;
            text(ren, c->label, cx - hh * 2, cy, c->w / 2, lh);
            col(ren, ink);
            int fx = cx + menufont_text_width(c->label, 1) / 2 + hh;
            tri(ren, fx, cy, hh, 1); tri(ren, fx + hh, cy, hh, 1);
            break;
        }
        case TI_UPDOWN: {
            int hh = c->h * 11 / 100;
            tri(ren, cx, cy - c->h * 22 / 100, hh, 2);
            fill_rect(ren, cx - hh / 5, cy - c->h * 22 / 100, hh * 2 / 5 + 1, c->h * 20 / 100);
            tri(ren, cx, cy + c->h * 2 / 100 - 1, hh, -2);
            text(ren, c->sub, cx, cy + c->h * 22 / 100, lw, c->h * 20 / 100);
            break;
        }
        default:
            if (c->badge && c->shape == TSH_CIRCLE) {   /* #154: the word, and the pad's letter in a small ring under it */
                text(ren, c->label, cx, cy - c->h * 6 / 100, c->w * 86 / 100, lh);   /* ATTACK as big as MAGIC */
                int br = c->h * 11 / 100, by = cy + c->h * 25 / 100;
                char bl[2] = { c->badge, 0 };
                col(ren, ink); disc(ren, cx, by, br);
                col(ren, fill); disc(ren, cx, by, br - (bw > 1 ? bw : 1));
                col(ren, ink); text(ren, bl, cx, by, br * 13 / 10, br * 13 / 10);
            } else text(ren, c->label, cx, cy, lw, lh);
            break;
        }
    }
}

/* what the controls show: when it is unchanged the cached texture is reused */
static void signature(const Touch *t, int sig[20])
{
    const TouchLayout *L = &t->L;
    int mask = 0, kx, ky;
    for (int i = 0; i < TC_COUNT && i < 31; i++) if (touch_ctl_down(t, i)) mask |= 1 << i;
    touch_knob(t, &kx, &ky);
    int v[20] = { L->win_w, L->win_h, L->cx, L->cy, L->cw, L->ch, t->size + 1000 * t->height + 10000 * t->pills, t->dialog, t->zoom_lit, mask, kx, ky,
                  L->overlay, L->panel, 10000 * t->labels + 1000 + 100 * t->modern + 10 * t->keys + t->speed_digit,
                  t->mctl, t->style, t->speed_strip, t->town, 0 };   /* [19] stays 0: touch_invalidate */
    memcpy(sig, v, sizeof v);
}

void touch_draw(Touch *t, SDL_Renderer *ren)
{
    if (!touch_visible(t)) return;
    int ow = 0, oh = 0;
    if (SDL_GetRendererOutputSize(ren, &ow, &oh) != 0 || ow <= 0) return;
    touch_resize(t, ow, oh);
    const TouchLayout *L = &t->L;
    /* portrait: the panel is the controls' own space, drawn solid; anywhere
     * else they share the screen with the picture, at the opacity setting */
    int alpha = L->panel ? 255 : 255 * t->opacity / 100;
    SDL_Texture *tex = (SDL_Texture *)t->cache;
    int sig[20];
    signature(t, sig);
    if (tex && memcmp(sig, t->cache_sig, sizeof sig)) {
        int tw = 0, th = 0;
        SDL_QueryTexture(tex, NULL, NULL, &tw, &th);
        if (tw != ow || th != oh) { SDL_DestroyTexture(tex); tex = NULL; t->cache = NULL; }
    }
    int fresh = 0;
    if (!tex && SDL_RenderTargetSupported(ren)) {
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, ow, oh);
        if (tex) { SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND); t->cache = tex; fresh = 1; }
    }
    SDL_BlendMode old;
    SDL_GetRenderDrawBlendMode(ren, &old);
    if (!tex) {                                  /* no render targets: draw straight, solid */
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
        draw_controls(t, ren, 0, 0);
        SDL_SetRenderDrawBlendMode(ren, old);
        return;
    }
    if (fresh || memcmp(sig, t->cache_sig, sizeof sig)) {
        SDL_Texture *prev = SDL_GetRenderTarget(ren);
        SDL_SetRenderTarget(ren, tex);
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
        SDL_RenderClear(ren);
        draw_controls(t, ren, 0, 0);
        SDL_SetRenderTarget(ren, prev);
        memcpy(t->cache_sig, sig, sizeof sig);
    }
    SDL_SetRenderDrawBlendMode(ren, old);
    SDL_SetTextureAlphaMod(tex, (Uint8)alpha);
    SDL_RenderCopy(ren, tex, NULL, NULL);
}

void touch_shutdown(Touch *t)
{
    if (t->cache) SDL_DestroyTexture((SDL_Texture *)t->cache);
    t->cache = NULL;
}
#endif
