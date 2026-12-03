/* test_touch.c — the on-screen touch controls (issue #54, port/touch.h).
 *
 * The layout, hit-test, joystick zones and multi-finger state are pure C, so
 * most of this runs without a window: it checks every control is reachable,
 * that two layouts (landscape 16:9 and portrait 9:16) keep every control inside
 * the window and non-overlapping, that fingers stay bound to the control they
 * began on and are independent of each other, and the stick's eight sectors
 * (the diagonals are the jump-walks).  Like test_present it is outside `make
 * test`.  With SDL it can also write the overlay over a game frame:
 *
 * usage: test_touch                           run the checks
 *        test_touch --shot OUTDIR [frame.ppm]  also write OUTDIR/overlay_{landscape,portrait}.png
 *                                             over a P6 PPM game frame (a gradient if none) */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "touch.h"
#include "physics.h"
#include "present.h"

static int checks, failures;
static void ck(int ok, const char *fmt, ...)
{
    va_list ap;
    checks++;
    if (ok) return;
    failures++;
    printf("  FAIL ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static const int SIZES[2][2] = { { 1280, 720 }, { 720, 1280 } };

static void centre(const TouchLayout *L, int id, int *x, int *y)
{
    *x = L->c[id].x + L->c[id].w / 2;
    *y = L->c[id].y + L->c[id].h / 2;
}

static void t_layout(void)
{
    printf("layout          ");
    for (int s = 0; s < 2; s++) {
        TouchLayout L;
        touch_layout(&L, SIZES[s][0], SIZES[s][1], 100);
        ck(L.portrait == (s == 1), "%dx%d portrait flag", L.win_w, L.win_h);
        int inside = 1;
        for (int i = 0; i < TC_SPDDN; i++) {   /* the laid-out controls; - SPEED + are regrouped cells (t_modern) */
            const TouchCtl *c = &L.c[i];
            if (c->x < 0 || c->y < 0 || c->x + c->w > L.win_w || c->y + c->h > L.win_h || c->w <= 0) inside = 0;
        }
        ck(inside, "%dx%d: every control lies inside the window", L.win_w, L.win_h);
        /* the stick sits bottom-left, sword/magic bottom-right, the key row on top */
        ck(L.stick_cx < L.win_w / 2 && L.stick_cy > L.win_h / 2, "%dx%d: stick bottom-left", L.win_w, L.win_h);
        ck(L.c[TC_SWORD].x > L.win_w / 2 && L.c[TC_MAGIC].x > L.stick_cx + L.stick_r, "%dx%d: sword/magic right of the stick", L.win_w, L.win_h);
        ck(L.c[TC_KEY0].y < L.win_h / 4, "%dx%d: digit row on top", L.win_w, L.win_h);
        /* no two controls overlap (bounding boxes; the stick's drawn ring counts) */
        int clash = 0;
        for (int i = 0; i < TC_SPDDN; i++)
            for (int j = i + 1; j < TC_SPDDN; j++) {
                const TouchCtl *a = &L.c[i], *b = &L.c[j];
                if (a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h) clash++;
            }
        ck(clash == 0, "%dx%d: %d overlapping control pairs", L.win_w, L.win_h, clash);
        /* the strip keeps its order: Z 1..9 Y N, left to right */
        int ordered = L.c[TC_ZOOM].x < L.c[TC_KEY0].x && !strcmp(L.c[TC_ZOOM].label, "Z");
        for (int i = 1; i < TC_NKEYS; i++) if (L.c[TC_KEY0 + i].x <= L.c[TC_KEY0 + i - 1].x) ordered = 0;
        ck(ordered && L.c[TC_KEY0].label[0] == '1' && L.c[TC_KEY0 + 9].label[0] == 'Y' && L.c[TC_KEY0 + 10].label[0] == 'N',
           "%dx%d: the strip is Z 1..9 Y N", L.win_w, L.win_h);
        /* the pills keep theirs: gear ESC SAVE LOAD MAP SPD ENTER FF */
        static const char *const pl[TC_NPILLS] = { "", "ESC", "SAVE", "LOAD", "MAP", "SPD", "ENTER", "FF" };
        int pills = 1;
        for (int i = 0; i < TC_NPILLS; i++) {
            if (strcmp(L.c[TC_PILL0 + i].label, pl[i])) pills = 0;
            if (i && L.c[TC_PILL0 + i].x <= L.c[TC_PILL0 + i - 1].x) pills = 0;
        }
        ck(pills && L.c[TC_GEAR].icon == TI_GEAR && L.c[TC_TURBO].icon == TI_FF, "%dx%d: the pills are gear ESC SAVE LOAD MAP SPD ENTER FF", L.win_w, L.win_h);
        /* the action cluster: sword and magic side by side, combo and jump above them */
        ck(L.c[TC_SWORD].y == L.c[TC_MAGIC].y && L.c[TC_SWORD].x < L.c[TC_MAGIC].x && L.c[TC_COMBO].y < L.c[TC_SWORD].y &&
           L.c[TC_JUMP].y == L.c[TC_COMBO].y && L.c[TC_JUMP].x < L.c[TC_COMBO].x && L.c[TC_COMBO].icon == TI_UPDOWN &&
           !strcmp(L.c[TC_COMBO].sub, "SWORD"), "%dx%d: SWORD MAGIC below, JUMP and the gold combo above", L.win_w, L.win_h);
    }
    /* size scales the controls; the extremes clamp */
    TouchLayout a, b, c;
    touch_layout(&a, 1280, 720, 100); touch_layout(&b, 1280, 720, 200); touch_layout(&c, 1280, 720, 9999);
    ck(b.stick_r > a.stick_r && c.stick_r == b.stick_r, "touch.size scales the stick (%d -> %d), clamped at 200%%", a.stick_r, b.stick_r);
    touch_layout(&a, 1, 1, 100);
    ck(a.unit >= 8, "a degenerate window does not crash or collapse to zero");
}

/* ---------------------------------------- layout round the game picture */
static void picture(int w, int h, int *cx, int *cy, int *cw, int *ch)
{
    present_content_rect_ex(FILTER_SMOOTH, w, h, 320, 200, 320, 240, 1, cx, cy, cw, ch);
}

static int meets_pic(const TouchCtl *c, const TouchLayout *L)
{
    return c->x < L->cx + L->cw && L->cx < c->x + c->w && c->y < L->cy + L->ch && L->cy < c->y + c->h;
}

static void t_layout_in(void)
{
    printf("layout in view  ");
    static const struct { const char *name; int w, h, overlay; } S[] = {
        { "16:9 landscape", 1280, 720, 1 },     /* 160 px pillars: too narrow, so overlay */
        { "20:9 landscape", 2400, 1080, 0 },    /* 480 px pillars: the controls fit beside the picture */
        { "phone portrait 9:19.5", 390, 844, 0 },
        { "tablet 4:3", 1024, 768, 1 },         /* the picture fills the window */
        { "tall portrait 9:16", 720, 1280, 0 },
    };
    for (unsigned s = 0; s < sizeof S / sizeof S[0]; s++) {
        int cx, cy, cw, ch;
        picture(S[s].w, S[s].h, &cx, &cy, &cw, &ch);
        TouchLayout L, nom;
        touch_layout_in(&L, S[s].w, S[s].h, 100, cx, cy, cw, ch);
        touch_layout(&nom, S[s].w, S[s].h, 100);
        int inside = 1, hits = 0, clash = 0, over = 0;
        for (int i = 0; i < TC_SPDDN; i++) {
            const TouchCtl *c = &L.c[i];
            if (c->x < 0 || c->y < 0 || c->x + c->w > L.win_w || c->y + c->h > L.win_h || c->w <= 0) inside = 0;
            hits += meets_pic(c, &L);
            over += c->over;
            for (int j = i + 1; j < TC_SPDDN; j++) {
                const TouchCtl *b = &L.c[j];
                if (c->x < b->x + b->w && b->x < c->x + c->w && c->y < b->y + b->h && b->y < c->y + c->h) clash++;
            }
        }
        ck(inside && clash == 0, "%s: controls inside the window, none overlapping (%d clashes)", S[s].name, clash);
        ck(L.overlay == S[s].overlay, "%s: overlay=%d, expected %d", S[s].name, L.overlay, S[s].overlay);
        if (!L.overlay) {
            ck(hits == 0 && over == 0, "%s: no control touches the picture (%d)", S[s].name, hits);
            ck(L.unit * 10 >= nom.unit * 7, "%s: controls not shrunk below 70%% (%d vs %d)", S[s].name, L.unit, nom.unit);
        } else {
            ck(over > 0 && L.unit == nom.unit, "%s: overlay keeps full size and flags what covers the picture (%d)", S[s].name, over);
        }
    }
    int cx, cy, cw, ch;
    TouchLayout L;
    /* portrait: the picture sits at the top, the panel below: strip, stick and buttons, pills */
    picture(390, 844, &cx, &cy, &cw, &ch);
    touch_layout_in(&L, 390, 844, 100, cx, cy, cw, ch);
    ck(cy == 0 && cw == 390 && ch == 292, "phone portrait: picture at the top, 390x292 (y=%d, %dx%d)", cy, cw, ch);
    ck(L.panel && L.panel_y == ch, "phone portrait: the controls own a panel from the picture's bottom edge (%d)", L.panel_y);
    ck(L.c[TC_KEY0].y >= ch && L.stick_cy - L.stick_r > L.c[TC_KEY0].y + L.c[TC_KEY0].h &&
       L.c[TC_ESC].y > L.stick_cy + L.stick_r && L.c[TC_ESC].y > L.c[TC_SWORD].y + L.c[TC_SWORD].h,
       "phone portrait: strip, then stick and buttons, then the pill row, all under the picture");
    ck(L.c[TC_GEAR].x < L.c[TC_TURBO].x && L.c[TC_TURBO].x + L.c[TC_TURBO].w > 390 * 9 / 10, "phone portrait: the pills span the width");
    /* the shipped proportions on a 1080x2400 phone: stick r = 0.17w, actions r = 0.09w */
    picture(1080, 2400, &cx, &cy, &cw, &ch);
    touch_layout_in(&L, 1080, 2400, 100, cx, cy, cw, ch);
    ck(!L.overlay && L.panel && L.stick_r == 1080 * 17 / 100 && L.c[TC_SWORD].w / 2 == 1080 * 9 / 100,
       "1080x2400: stick r %d (183), actions r %d (97)", L.stick_r, L.c[TC_SWORD].w / 2);
    touch_layout_in(&L, 1080, 2400, 50, cx, cy, cw, ch);
    ck(L.stick_r == 1080 * 17 / 200, "touch.size 50%% halves the stick in the panel (%d)", L.stick_r);
    touch_layout_in(&L, 1080, 2400, 200, cx, cy, cw, ch);
    ck(!L.overlay && L.stick_r > 1080 * 17 / 100, "touch.size 200%% still fits the panel, as big as it can (%d)", L.stick_r);
    /* the legacy call (picture = whole window) is the plain overlay */
    touch_layout(&L, 1280, 720, 100);
    ck(L.overlay && L.c[TC_KEY0].over, "touch_layout() without a picture is the overlay layout");
    /* landscape beside the picture: stick in the left column, buttons and menu keys in the right */
    picture(2400, 1080, &cx, &cy, &cw, &ch);
    touch_layout_in(&L, 2400, 1080, 100, cx, cy, cw, ch);
    ck(L.c[TC_STICK].x + L.c[TC_STICK].w <= cx && L.c[TC_KEY0 + 10].x + L.c[TC_KEY0 + 10].w <= cx, "20:9: stick and digits in the left column");
    ck(L.c[TC_SWORD].x >= cx + cw && L.c[TC_MAGIC].x >= cx + cw && L.c[TC_ESC].x >= cx + cw && L.c[TC_QLOAD].x >= cx + cw, "20:9: sword, magic and menu keys in the right column");
    ck(touch_hit(&L, L.c[TC_KEY0 + 4].x + 2, L.c[TC_KEY0 + 4].y + 2) == TC_KEY0 + 4, "20:9: the gridded digits are hittable");
    /* a phone held sideways: 844x390 -> 520 px picture, 162 px columns, scaled to fit */
    picture(844, 390, &cx, &cy, &cw, &ch);
    touch_layout_in(&L, 844, 390, 100, cx, cy, cw, ch);
    ck(!L.overlay && !L.panel, "844x390 landscape phone: controls fit in the columns (unit %d), no opaque panel", L.unit);
    /* touch_to_frame maps the picture to the 320x200 frame */
    int fx, fy;
    picture(390, 844, &cx, &cy, &cw, &ch);
    touch_layout_in(&L, 390, 844, 100, cx, cy, cw, ch);
    ck(touch_to_frame(&L, 195, 146, 320, 200, &fx, &fy) && fx == 160 && fy == 100, "touch_to_frame: the centre of the picture is (160,100) (%d,%d)", fx, fy);
    ck(!touch_to_frame(&L, 195, 600, 320, 200, &fx, &fy), "touch_to_frame: below the picture is outside");
    /* Touch: content and dialog mode, and a tap on nothing is an event */
    Touch t;
    touch_init(&t, TOUCH_ON, -1, -1);
    touch_set_content(&t, 390, 844, cx, cy, cw, ch);
    ck(!t.L.overlay && t.L.win_h == 844, "touch_set_content lays out for the picture");
    touch_set_dialog(&t, 1);
    ck(!strcmp(t.L.c[TC_ITEMS].label, "OK") && !strcmp(t.L.c[TC_ESC].label, "CANCEL") && !strcmp(t.L.c[TC_SWORD].label, "PICK") &&
       t.L.c[TC_COMBO].icon == TI_NONE, "dialog mode relabels Items/Esc/Sword and blanks the combo");
    touch_resize(&t, 400, 800);
    ck(!strcmp(t.L.c[TC_ITEMS].label, "OK"), "...and keeps them across a resize");
    touch_set_dialog(&t, 0);
    ck(!strcmp(t.L.c[TC_ITEMS].label, "ENTER") && t.L.c[TC_COMBO].icon == TI_UPDOWN, "...and restores them");
    touch_set_content(&t, 390, 844, cx, cy, cw, ch);
    TouchEvent e;
    touch_finger_down(&t, 1, 100, 100);                 /* on the picture, on no control */
    ck(touch_next_event(&t, &e) && e.kind == TEV_TAP && e.x == 100 && e.y == 100, "a touch on the picture is a TEV_TAP with its position");
    touch_finger_up(&t, 1);
}

static void t_hit(void)
{
    printf("hit-test        ");
    for (int s = 0; s < 2; s++) {
        TouchLayout L;
        touch_layout(&L, SIZES[s][0], SIZES[s][1], 100);
        int all = 1;
        for (int i = 0; i < TC_SPDDN; i++) {
            int x, y;
            centre(&L, i, &x, &y);
            if (touch_hit(&L, x, y) != i) { all = 0; printf("\n  %dx%d control %d centre hit %d", L.win_w, L.win_h, i, touch_hit(&L, x, y)); }
        }
        ck(all, "%dx%d: every control's centre hits itself", L.win_w, L.win_h);
        ck(touch_hit(&L, L.win_w / 2, L.win_h / 2) == TC_NONE, "%dx%d: the middle of the window is empty", L.win_w, L.win_h);
        ck((touch_hit(&L, 0, 0) == TC_NONE) && (touch_hit(&L, L.win_w - 1, L.win_h - 1) == TC_NONE),
           "%dx%d: the corners are empty", L.win_w, L.win_h);
        /* circles are circles: the bounding-box corner of Sword misses it */
        const TouchCtl *sw = &L.c[TC_SWORD];
        ck(touch_hit(&L, sw->x + 1, sw->y + 1) != TC_SWORD, "%dx%d: sword's box corner is outside its circle", L.win_w, L.win_h);
        /* the stick's zone reaches past its ring, but not as far as 2x */
        ck(touch_hit(&L, L.stick_cx + L.stick_r * 12 / 10, L.stick_cy) == TC_STICK, "%dx%d: just outside the ring still grabs the stick", L.win_w, L.win_h);
        ck(touch_hit(&L, L.stick_cx, L.stick_cy - L.stick_r * 2) != TC_STICK, "%dx%d: twice the radius is not the stick", L.win_w, L.win_h);
    }
}

static void t_stick(void)
{
    printf("stick zones     ");
    int r = 100;
    ck(touch_stick_dirs(0, 0, r) == 0 && touch_stick_dirs(15, -15, r) == 0, "the dead zone gives nothing");
    ck(touch_stick_dirs(80, 0, r) == DIR_RIGHT, "right walks right");
    ck(touch_stick_dirs(-80, 0, r) == DIR_LEFT, "left walks left");
    ck(touch_stick_dirs(0, -80, r) == DIR_UP, "up jumps");
    ck(touch_stick_dirs(0, 80, r) == DIR_DOWN, "down kneels");
    ck(touch_stick_dirs(60, -60, r) == (DIR_UP | DIR_RIGHT), "up-right is the right jump-walk");
    ck(touch_stick_dirs(-60, -60, r) == (DIR_UP | DIR_LEFT), "up-left is the left jump-walk");
    ck(touch_stick_dirs(60, 60, r) == (DIR_DOWN | DIR_RIGHT), "down-right: kneel and face right");
    ck(touch_stick_dirs(-60, 60, r) == (DIR_DOWN | DIR_LEFT), "down-left: kneel and face left");
    /* a slightly tilted horizontal stays a plain walk; sector edge at 22.5 deg */
    ck(touch_stick_dirs(90, -20, r) == DIR_RIGHT, "a small upward tilt is still a plain right");
    ck(touch_stick_dirs(90, -50, r) == (DIR_UP | DIR_RIGHT), "past 22.5 degrees it becomes a jump-walk");
    ck(touch_stick_dirs(-20, -90, r) == DIR_UP, "a small sideways tilt is still a plain jump");
    /* the eight sectors partition the circle: every direction outside the dead zone sets 1 or 2 bits */
    int ok = 1;
    for (int a = 0; a < 360; a += 5) {
        static const int cx[8] = { 100, 71, 0, -71, -100, -71, 0, 71 }, cy[8] = { 0, -71, -100, -71, 0, 71, 100, 71 };
        int k = a / 45, f = a % 45;
        int x = cx[k] + (cx[(k + 1) % 8] - cx[k]) * f / 45, y = cy[k] + (cy[(k + 1) % 8] - cy[k]) * f / 45;
        int d = touch_stick_dirs(x, y, r);
        if (d == 0 || ((d & DIR_LEFT) && (d & DIR_RIGHT)) || ((d & DIR_UP) && (d & DIR_DOWN))) ok = 0;
    }
    ck(ok, "no angle is dead and none sets opposite bits");
}

static void t_fingers(void)
{
    printf("multi-touch     ");
    Touch t;
    touch_init(&t, TOUCH_ON, -1, -1);
    touch_resize(&t, 1280, 720);
    const TouchLayout *L = &t.L;
    int x, y, ex, ey;

    ck(touch_dirs(&t) == 0 && touch_buttons(&t) == 0 && !touch_menu_held(&t), "nothing held to begin with");

    /* finger 1 on the stick, pushed up-right; finger 2 on sword: independent */
    touch_finger_down(&t, 1, L->stick_cx, L->stick_cy);
    ck(touch_dirs(&t) == 0, "a finger on the stick centre is neutral");
    touch_finger_move(&t, 1, L->stick_cx + L->stick_r * 7 / 10, L->stick_cy - L->stick_r * 7 / 10);
    ck(touch_dirs(&t) == (DIR_UP | DIR_RIGHT), "stick finger pushed up-right");
    centre(L, TC_SWORD, &x, &y);
    touch_finger_down(&t, 2, x, y);
    ck(touch_buttons(&t) == 1 && touch_dirs(&t) == (DIR_UP | DIR_RIGHT), "sword down while the stick is held: both register");
    centre(L, TC_MAGIC, &x, &y);
    touch_finger_down(&t, 3, x, y);
    ck(touch_buttons(&t) == 3, "a third finger adds magic");
    touch_finger_up(&t, 2);
    ck(touch_buttons(&t) == 2 && touch_dirs(&t) == (DIR_UP | DIR_RIGHT), "lifting sword leaves magic and the stick alone");
    touch_finger_up(&t, 1);
    ck(touch_dirs(&t) == 0 && touch_buttons(&t) == 2, "lifting the stick finger stops the walk only");
    touch_finger_up(&t, 3);
    ck(touch_buttons(&t) == 0, "all fingers up: nothing held");

    /* each finger stays bound to the control it began on */
    centre(L, TC_SWORD, &x, &y);
    touch_finger_down(&t, 4, x, y);
    centre(L, TC_MAGIC, &ex, &ey);
    touch_finger_move(&t, 4, ex, ey);
    ck(touch_buttons(&t) == 1, "a finger that slides from sword onto magic is still sword");
    touch_finger_move(&t, 4, L->win_w / 2, L->win_h / 2);
    ck(touch_buttons(&t) == 1, "...and sliding off the controls does not release it");
    touch_finger_up(&t, 4);
    /* a finger that starts on empty ground does nothing, even if it slides onto a button */
    touch_finger_down(&t, 5, L->win_w / 2, L->win_h / 2);
    centre(L, TC_SWORD, &x, &y);
    touch_finger_move(&t, 5, x, y);
    ck(touch_buttons(&t) == 0, "a finger that starts on nothing never presses sword");
    touch_finger_up(&t, 5);
    /* a finger that starts on the stick and wanders outside the ring keeps steering */
    touch_finger_down(&t, 6, L->stick_cx, L->stick_cy);
    touch_finger_move(&t, 6, L->stick_cx - L->stick_r * 3, L->stick_cy);
    ck(touch_dirs(&t) == DIR_LEFT, "the stick keeps steering past the ring");
    int kx, ky;
    touch_knob(&t, &kx, &ky);
    ck(kx == L->stick_cx - L->stick_r && ky == L->stick_cy, "...and the drawn knob is clamped to the ring (%d,%d)", kx, ky);
    touch_finger_up(&t, 6);
    touch_knob(&t, &kx, &ky);
    ck(kx == L->stick_cx && ky == L->stick_cy, "the knob re-centres when released");

    /* the combo: UP + DOWN held, sword pulsing */
    centre(L, TC_COMBO, &x, &y);
    touch_finger_down(&t, 7, x, y);
    ck(touch_dirs(&t) == (DIR_UP | DIR_DOWN), "combo holds up and down");
    ck(touch_combo_held(&t) && touch_buttons(&t) == 0, "combo is level-reported; the pulse comes from autoatk.h");
    touch_finger_up(&t, 7);

    /* JUMP holds up; SWORD is also reported for the cavern's auto-fire */
    centre(L, TC_JUMP, &x, &y);
    touch_finger_down(&t, 9, x, y);
    ck(touch_dirs(&t) == DIR_UP && touch_buttons(&t) == 0, "jump holds up");
    touch_finger_up(&t, 9);
    centre(L, TC_SWORD, &x, &y);
    touch_finger_down(&t, 9, x, y);
    ck(touch_sword_held(&t) && touch_buttons(&t) == 1, "sword: the button bit, and touch_sword_held for the auto-fire");
    touch_finger_up(&t, 9);
    ck(!touch_sword_held(&t), "...released");

    /* items is held, and queues an event */
    centre(L, TC_ITEMS, &x, &y);
    touch_finger_down(&t, 8, x, y);
    ck(touch_menu_held(&t), "items is held while touched");
    touch_finger_up(&t, 8);
    ck(!touch_menu_held(&t), "...and released");

    /* more fingers than slots: extra ones are dropped, not crashes */
    for (int i = 0; i < 20; i++) touch_finger_down(&t, 100 + i, L->win_w / 2, L->win_h / 2);
    for (int i = 0; i < 20; i++) touch_finger_up(&t, 100 + i);
    ck(touch_dirs(&t) == 0, "twenty fingers on nothing is harmless");
}

/* #143: the game reads the controls once a step; a tap between two reads must count once, a hold exactly as the level */
static void t_latch(void)
{
    printf("tap latch       ");
    Touch t;
    TouchSample s;
    touch_init(&t, TOUCH_ON, -1, -1);
    touch_resize(&t, 1280, 720);
    const TouchLayout *L = &t.L;
    int x, y;
    const int r7 = L->stick_r * 7 / 10;

    touch_take(&t, &s);
    ck(s.dirs == 0 && s.buttons == 0 && !s.sword && !s.combo, "nothing pressed: an empty sample");

    /* SWORD tapped and lifted between two reads */
    centre(L, TC_SWORD, &x, &y);
    touch_finger_down(&t, 1, x, y);
    touch_finger_up(&t, 1);
    ck(touch_buttons(&t) == 0 && !touch_sword_held(&t), "the level calls still say nothing is held");
    touch_take(&t, &s);
    ck(s.buttons == 1 && s.sword, "a sword tap shorter than a step reaches that step (button bit and auto-fire)");
    touch_take(&t, &s);
    ck(s.buttons == 0 && !s.sword, "...once: the next step sees nothing");

    /* SWORD held over three reads, then lifted: the level, no extra step */
    touch_finger_down(&t, 2, x, y);
    int held = 1;
    for (int i = 0; i < 3; i++) { touch_take(&t, &s); held &= s.buttons == 1 && s.sword; }
    ck(held, "a held sword reads as held on every step");
    touch_finger_up(&t, 2);
    touch_take(&t, &s);
    ck(s.buttons == 0 && !s.sword, "lifting a held sword is not a new press: the step after reads nothing");

    /* MAGIC tap */
    centre(L, TC_MAGIC, &x, &y);
    touch_finger_down(&t, 3, x, y);
    touch_finger_up(&t, 3);
    touch_take(&t, &s);
    ck(s.buttons == 2 && !s.sword, "a magic tap counts once");
    touch_take(&t, &s);
    ck(s.buttons == 0, "...and is gone after");

    /* JUMP tap: UP for one step */
    centre(L, TC_JUMP, &x, &y);
    touch_finger_down(&t, 4, x, y);
    touch_finger_up(&t, 4);
    touch_take(&t, &s);
    ck(s.dirs == DIR_UP && s.buttons == 0, "a jump tap holds UP for one step");
    touch_take(&t, &s);
    ck(s.dirs == 0, "...one only");

    /* COMBO tap: UP+DOWN and the combo flag for one step */
    centre(L, TC_COMBO, &x, &y);
    touch_finger_down(&t, 5, x, y);
    touch_finger_up(&t, 5);
    touch_take(&t, &s);
    ck(s.dirs == (DIR_UP | DIR_DOWN) && s.combo && s.buttons == 0, "a combo tap: UP+DOWN and the combo pulse for one step");
    touch_take(&t, &s);
    ck(s.dirs == 0 && !s.combo, "...one only");

    /* the stick flicked left and let go between two reads */
    touch_finger_down(&t, 6, L->stick_cx, L->stick_cy);
    touch_finger_move(&t, 6, L->stick_cx - r7, L->stick_cy);
    touch_finger_up(&t, 6);
    touch_take(&t, &s);
    ck(s.dirs == DIR_LEFT, "a stick flick steers for one step (dirs %#x)", s.dirs);
    touch_take(&t, &s);
    ck(s.dirs == 0, "...one only");

    /* the stick held right over reads, then let go: the level, no extra step */
    touch_finger_down(&t, 7, L->stick_cx, L->stick_cy);
    touch_finger_move(&t, 7, L->stick_cx + r7, L->stick_cy);
    held = 1;
    for (int i = 0; i < 3; i++) { touch_take(&t, &s); held &= s.dirs == DIR_RIGHT; }
    ck(held, "a held stick reads as held on every step");
    /* a wobble through up-right and back, inside one step, while still holding right */
    touch_finger_move(&t, 7, L->stick_cx + r7, L->stick_cy - r7);
    touch_finger_move(&t, 7, L->stick_cx + r7, L->stick_cy);
    touch_take(&t, &s);
    ck(s.dirs == DIR_RIGHT, "a held stick that wobbles steers where it points (dirs %#x)", s.dirs);
    /* turned from right to left inside one step and held: left, not both */
    touch_finger_move(&t, 7, L->stick_cx - r7, L->stick_cy);
    touch_take(&t, &s);
    ck(s.dirs == DIR_LEFT, "a held stick turned around reads only where it points now (dirs %#x)", s.dirs);
    touch_finger_up(&t, 7);
    touch_take(&t, &s);
    ck(s.dirs == 0, "letting go of a held stick: the next step stops");

    /* a held stick let go and tapped again inside one step: one more step that way */
    touch_finger_down(&t, 8, L->stick_cx + r7, L->stick_cy);
    touch_take(&t, &s);
    touch_finger_up(&t, 8);
    touch_finger_down(&t, 8, L->stick_cx + r7, L->stick_cy);
    touch_finger_up(&t, 8);
    touch_take(&t, &s);
    ck(s.dirs == DIR_RIGHT, "release-and-tap inside a step is a new press (dirs %#x)", s.dirs);
    touch_take(&t, &s);
    ck(s.dirs == 0, "...one only");

    /* the stick held and a sword tapped meanwhile: both */
    touch_finger_down(&t, 9, L->stick_cx - r7, L->stick_cy);
    centre(L, TC_SWORD, &x, &y);
    touch_finger_down(&t, 10, x, y);
    touch_finger_up(&t, 10);
    touch_take(&t, &s);
    ck(s.dirs == DIR_LEFT && s.buttons == 1 && s.sword, "a sword tap while walking: walk and swing");
    touch_finger_up(&t, 9);
    touch_take(&t, &s);

    /* forgetting: a NULL take (a dialog or pause had the fingers) and touch_release */
    touch_finger_down(&t, 11, x, y);
    touch_finger_up(&t, 11);
    touch_take(&t, NULL);
    touch_take(&t, &s);
    ck(s.buttons == 0 && !s.sword, "a NULL take forgets the tap (a dialog used it)");
    touch_finger_down(&t, 12, x, y);
    touch_finger_up(&t, 12);
    touch_release(&t);
    touch_take(&t, &s);
    ck(s.buttons == 0 && !s.sword, "touch_release forgets the tap too");

    /* hidden: nothing, latched or not */
    touch_init(&t, TOUCH_AUTO, -1, -1);
    touch_resize(&t, 1280, 720);
    touch_finger_down(&t, 13, x, y);
    touch_finger_up(&t, 13);
    touch_note_other_input(&t);
    touch_take(&t, &s);
    ck(s.buttons == 0 && s.dirs == 0, "keyboard use hides the overlay and drops its taps");
}

static void t_events(void)
{
    printf("one-shot keys   ");
    Touch t;
    touch_init(&t, TOUCH_ON, -1, -1);
    touch_resize(&t, 1280, 720);
    const TouchLayout *L = &t.L;
    int x, y;
    TouchEvent e;
    centre(L, TC_ESC, &x, &y);   touch_finger_down(&t, 1, x, y);
    centre(L, TC_QSAVE, &x, &y); touch_finger_down(&t, 2, x, y);
    centre(L, TC_QLOAD, &x, &y); touch_finger_down(&t, 3, x, y);
    centre(L, TC_KEY0 + 4, &x, &y); touch_finger_down(&t, 4, x, y);
    centre(L, TC_KEY0 + 9, &x, &y); touch_finger_down(&t, 5, x, y);
    centre(L, TC_KEY0 + 10, &x, &y); touch_finger_down(&t, 6, x, y);
    int ok = touch_next_event(&t, &e) && e.kind == TEV_ESC;
    ok &= touch_next_event(&t, &e) && e.kind == TEV_QSAVE;
    ok &= touch_next_event(&t, &e) && e.kind == TEV_QLOAD;
    ok &= touch_next_event(&t, &e) && e.kind == TEV_CHAR && e.ch == '5';
    ok &= touch_next_event(&t, &e) && e.kind == TEV_CHAR && e.ch == 'Y';
    ok &= touch_next_event(&t, &e) && e.kind == TEV_CHAR && e.ch == 'N';
    ck(ok, "esc, save, load, '5', Y, N arrive in order");
    ck(!touch_next_event(&t, &e), "the queue then drains");
    touch_finger_move(&t, 1, x, y);
    ck(!touch_next_event(&t, &e), "holding or sliding a key does not repeat it");
    for (int i = 1; i <= 6; i++) touch_finger_up(&t, i);
    for (int i = 0; i < 40; i++) { centre(L, TC_KEY0, &x, &y); touch_finger_down(&t, 9, x, y); touch_finger_up(&t, 9); }
    int n = 0; while (touch_next_event(&t, &e)) n++;
    ck(n == TOUCH_EVQ, "the queue is bounded (%d)", n);
    /* #139: the gear, map, speed and zoom keys */
    static const struct { int id, kind; } K[] = { { TC_GEAR, TEV_MENU }, { TC_MAP, TEV_MAP }, { TC_SPEED, TEV_SPEED }, { TC_ZOOM, TEV_ZOOM } };
    ok = 1;
    for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) {
        centre(L, K[i].id, &x, &y); touch_finger_down(&t, 20, x, y); touch_finger_up(&t, 20);
        if (!touch_next_event(&t, &e) || e.kind != K[i].kind) ok = 0;
    }
    ck(ok, "gear -> the menu, MAP -> the map, SPD -> the speed dialog, Z -> zoom");
    /* the haptic counter: one per press on a control, none on empty ground or a slide */
    unsigned p0 = t.presses;
    centre(L, TC_SWORD, &x, &y); touch_finger_down(&t, 21, x, y);
    touch_finger_move(&t, 21, x + 3, y);
    centre(L, TC_MAGIC, &x, &y); touch_finger_down(&t, 22, x, y);
    touch_finger_down(&t, 23, L->win_w / 2, L->win_h / 2);
    ck(t.presses - p0 == 2, "presses counts control presses only (%u)", t.presses - p0);
    for (int i = 21; i <= 23; i++) touch_finger_up(&t, i);
    while (touch_next_event(&t, &e)) { }
}

/* Modern UI (#152, #145): no Z / digits / Y N in play, the speed's - SPEED + instead, the keys a
 * prompt reads only while it reads them, the SPD pill as ZOOM; off is the strip as it was */
static int tap(Touch *t, int id, TouchEvent *e)
{
    int x, y;
    centre(&t->L, id, &x, &y);
    touch_finger_down(t, 40, x, y); touch_finger_up(t, 40);
    return touch_next_event(t, e) ? e->kind : TEV_NONE;
}
static int strip_cells_shown(const TouchLayout *L)
{
    int n = L->c[TC_ZOOM].w > 0;
    for (int i = 0; i < TC_NKEYS; i++) n += L->c[TC_KEY0 + i].w > 0;
    return n;
}
static int no_overlap(const TouchLayout *L)
{
    for (int i = 0; i < TC_COUNT; i++)
        for (int j = i + 1; j < TC_COUNT; j++) {
            const TouchCtl *a = &L->c[i], *b = &L->c[j];
            if (a->w > 0 && b->w > 0 && a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h) {
                if (a->shape == TSH_CIRCLE && b->shape == TSH_CIRCLE) {   /* two discs: their boxes may meet (#154's diamond) */
                    long dx = (a->x + a->w / 2) - (b->x + b->w / 2), dy = (a->y + a->h / 2) - (b->y + b->h / 2), rr = a->w / 2 + b->w / 2;
                    if (dx * dx + dy * dy >= rr * rr) continue;
                }
                return 0;
            }
        }
    return 1;
}
static void t_modern(void)
{
    printf("modern UI strip ");
    Touch t;
    TouchEvent e;
    int cx, cy, cw, ch;
    touch_init(&t, TOUCH_ON, -1, -1);
    picture(1080, 2400, &cx, &cy, &cw, &ch);
    touch_set_content(&t, 1080, 2400, cx, cy, cw, ch);
    const TouchLayout *L = &t.L;
    ck(!t.modern && strip_cells_shown(L) == TC_NSTRIP && L->c[TC_SPDDN].w == 0 && !strcmp(L->c[TC_SPEED].label, "SPD"),
       "off by default: Z 1..9 Y N, no - / +, the SPD pill");
    int z0 = L->c[TC_ZOOM].x, zy = L->c[TC_ZOOM].y, nr = L->c[TC_KEY0 + 10].x + L->c[TC_KEY0 + 10].w;
    touch_set_modern(&t, 1);
    touch_set_speed(&t, 6);
    ck(strip_cells_shown(L) == 0, "on: no Z, digits or Y / N in play");
    ck(L->c[TC_SPDDN].w == 0 && L->c[TC_SPDVAL].w == 0 && L->c[TC_SPDUP].w == 0, "#154: the speed strip is hidden by default (the menu sets the speed)");
    touch_set_speed_strip(&t, 1);               /* the Controls page's Speed buttons row */
    ck(L->c[TC_SPDDN].w > 0 && L->c[TC_SPDDN].x == z0 && L->c[TC_SPDDN].y != zy && L->c[TC_SPDDN].y > L->c[TC_GEAR].y && L->c[TC_SPDVAL].x > L->c[TC_SPDDN].x &&
       L->c[TC_SPDUP].x > L->c[TC_SPDVAL].x && L->c[TC_SPDUP].x + L->c[TC_SPDUP].w == nr,
       "on: - SPEED + across the strip's whole row (under #154's system row), in that order");
    ck(!strcmp(L->c[TC_SPDDN].label, "-") && !strcmp(L->c[TC_SPDUP].label, "+") && !strcmp(L->c[TC_SPDVAL].label, "SPEED 6"),
       "the labels: -, SPEED 6, + (%s)", L->c[TC_SPDVAL].label);
    touch_set_speed(&t, 9);
    ck(!strcmp(L->c[TC_SPDVAL].label, "SPEED 9"), "the readout follows the speed");
    ck(no_overlap(L), "on: nothing overlaps");
    ck(tap(&t, TC_SPDDN, &e) == TEV_SPEED_DN && tap(&t, TC_SPDUP, &e) == TEV_SPEED_UP, "- and + send the speed steps");
    ck(tap(&t, TC_SPDVAL, &e) == TEV_NONE, "the readout is not a button (no F9 dialog)");
    ck(!strcmp(L->c[TC_SPEED].label, "ZOOM") && tap(&t, TC_SPEED, &e) == TEV_ZOOM, "the SPD pill is ZOOM");
    /* a prompt for Y / N: two big keys, nothing else */
    touch_set_keys(&t, TK_YN);
    ck(strip_cells_shown(L) == 2 && L->c[TC_SPDDN].w == 0 && L->c[TC_KEY0 + 9].x == z0 && L->c[TC_KEY0 + 10].x + L->c[TC_KEY0 + 10].w == nr &&
       L->c[TC_KEY0 + 9].w > 3 * L->c[TC_KEY0 + 9].h, "Y / N alone: two keys over the whole strip, no speed");
    ck(tap(&t, TC_KEY0 + 9, &e) == TEV_CHAR && e.ch == 'Y' && tap(&t, TC_KEY0 + 10, &e) == TEV_CHAR && e.ch == 'N', "...that type Y and N");
    touch_set_keys(&t, TK_DIGITS);
    ck(strip_cells_shown(L) == 9 && L->c[TC_ZOOM].w == 0 && L->c[TC_KEY0 + 9].w == 0, "a digit prompt: 1..9 only");
    ck(tap(&t, TC_KEY0 + 4, &e) == TEV_CHAR && e.ch == '5', "...that type");
    touch_set_keys(&t, TK_DIGITS | TK_YN);
    ck(strip_cells_shown(L) == 11 && L->c[TC_ZOOM].w == 0 && !strcmp(L->c[TC_KEY0 + 10].label, "N"), "a name box: 1..9 Y N, no Z");
    ck(no_overlap(L), "...nothing overlaps");
    /* #152 step 2: the sage's name box, one wide NEW key; the prompts' SWORD / MAGIC labels */
    touch_set_keys(&t, TK_NEW);
    ck(strip_cells_shown(L) == 1 && L->c[TC_KEY0 + 9].x == z0 && L->c[TC_KEY0 + 9].x + L->c[TC_KEY0 + 9].w == nr &&
       !strcmp(L->c[TC_KEY0 + 9].label, "NEW") && L->c[TC_SPDDN].w == 0, "the sage's box: one NEW key over the whole strip");
    ck(tap(&t, TC_KEY0 + 9, &e) == TEV_NEWNAME, "...that asks for the default name, not an 'N'");
    ck(no_overlap(L), "...nothing overlaps");
    ck(!strcmp(L->c[TC_SWORD].label, "ATTACK") && !strcmp(L->c[TC_MAGIC].label, "MAGIC"), "ATTACK / MAGIC (#154's modern look) until a prompt says");
    touch_set_labels(&t, TL_PICKBACK);
    ck(!strcmp(L->c[TC_SWORD].label, "PICK") && !strcmp(L->c[TC_MAGIC].label, "BACK") && !strcmp(L->c[TC_ITEMS].label, "OK") &&
       !strcmp(L->c[TC_JUMP].label, "JUMP"), "the sage's box: PICK, BACK, the START pill reads OK (not a dialog: JUMP stays)");
    ck(tap(&t, TC_ITEMS, &e) == TEV_ITEMS, "...and still sends Enter");
    touch_set_labels(&t, TL_CLASSIC);
    ck(!strcmp(L->c[TC_SWORD].label, "ATTACK") && !strcmp(L->c[TC_ITEMS].label, "START"), "no prompt again: the modern look's labels");
    touch_set_keys(&t, TK_YN);
    touch_set_dialog(&t, 1);
    ck(!strcmp(L->c[TC_SWORD].label, "PICK") && !strcmp(L->c[TC_MAGIC].label, "DEL"), "a dialog, classic labels: PICK / DEL");
    touch_set_labels(&t, TL_YESNO);
    ck(!strcmp(L->c[TC_SWORD].label, "YES") && !strcmp(L->c[TC_MAGIC].label, "NO") && !strcmp(L->c[TC_ESC].label, "CANCEL") &&
       strip_cells_shown(L) == 2, "Sure?(Y/N): SWORD reads YES, MAGIC NO, the big Y / N keys stay");
    touch_set_labels(&t, TL_OKBACK);
    ck(!strcmp(L->c[TC_SWORD].label, "OK") && !strcmp(L->c[TC_MAGIC].label, "BACK"), "a list or a digit: OK / BACK");
    touch_set_labels(&t, 99);
    ck(t.labels == TL_CLASSIC && !strcmp(L->c[TC_SWORD].label, "PICK"), "an unknown style is classic");
    touch_set_dialog(&t, 0);
    touch_set_keys(&t, 0);
    touch_set_dialog(&t, 1);
    ck(strip_cells_shown(L) == 0 && L->c[TC_SPDDN].w == 0, "a dialog that reads no keys: an empty strip");
    touch_set_dialog(&t, 0);
    ck(L->c[TC_SPDVAL].w > 0, "...and the speed back after it");
    /* landscape: the 4 x 3 grid in the left column */
    picture(2400, 1080, &cx, &cy, &cw, &ch);
    touch_set_content(&t, 2400, 1080, cx, cy, cw, ch);
    ck(L->c[TC_SPDVAL].w > 0 && L->c[TC_SPDVAL].y < L->c[TC_SPDDN].y && L->c[TC_SPDDN].y == L->c[TC_SPDUP].y &&
       L->c[TC_SPDDN].x < L->c[TC_SPDUP].x && L->c[TC_SPDUP].x + L->c[TC_SPDUP].w <= cx && no_overlap(L),
       "20:9: the speed on the grid's first row, - and + on the second, in the left column");
    touch_set_keys(&t, TK_YN);
    ck(L->c[TC_KEY0 + 9].y < L->c[TC_KEY0 + 10].y && L->c[TC_KEY0 + 10].x + L->c[TC_KEY0 + 10].w <= cx, "20:9: Y over N");
    touch_set_keys(&t, TK_NEW);
    ck(strip_cells_shown(L) == 1 && L->c[TC_KEY0 + 9].x + L->c[TC_KEY0 + 9].w <= cx && L->c[TC_KEY0 + 9].h > 0 && no_overlap(L),
       "20:9: NEW on the grid, in the left column");
    touch_set_keys(&t, 0);
    touch_set_modern(&t, 0);
    ck(strip_cells_shown(L) == TC_NSTRIP && L->c[TC_SPDVAL].w == 0 && !strcmp(L->c[TC_SPEED].label, "SPD") && tap(&t, TC_SPEED, &e) == TEV_SPEED,
       "off again: the strip and SPD as they were");
}

/* #154: the modern look (Modern UI or Modern controls) and Modern controls' own JUMP */
static void t_controls(void)
{
    printf("modern controls ");
    static const struct { int w, h; } SZ[] = { {1080, 2400}, {2400, 1080}, {390, 844}, {844, 390}, {1280, 720}, {1024, 768}, {720, 1280} };
    for (unsigned k = 0; k < sizeof SZ / sizeof SZ[0]; k++) {
        int w = SZ[k].w, h = SZ[k].h, cx, cy, cw, ch;
        Touch t;
        touch_init(&t, TOUCH_ON, -1, -1);
        picture(w, h, &cx, &cy, &cw, &ch);
        touch_set_content(&t, w, h, cx, cy, cw, ch);
        touch_set_controls(&t, 1);
        const TouchLayout *L = &t.L;
        ck(t.style == TST_MODERN && L->style == TST_MODERN, "%dx%d: Modern controls pick the modern look", w, h);
        ck(L->c[TC_ESC].w == 0 && L->c[TC_QSAVE].w == 0 && L->c[TC_QLOAD].w == 0, "%dx%d: no ESC, SAVE or LOAD pill", w, h);
        ck(L->c[TC_GEAR].w > 0 && L->c[TC_ITEMS].w > 0 && L->c[TC_MAP].w > 0 && L->c[TC_SPEED].w > 0 && L->c[TC_TURBO].w > 0 &&
           !strcmp(L->c[TC_ITEMS].label, "START") && !strcmp(L->c[TC_SPEED].label, "ZOOM"), "%dx%d: gear, START, MAP, ZOOM, FF", w, h);
        ck(no_overlap(L), "%dx%d: nothing overlaps", w, h);
        int inside = 1, clear = 1;
        for (int i = 0; i < TC_COUNT; i++) {
            const TouchCtl *c = &L->c[i];
            if (c->w <= 0) continue;
            if (c->x < 0 || c->y < 0 || c->x + c->w > w || c->y + c->h > h) inside = 0;
            if (!L->overlay && meets_pic(c, L)) clear = 0;
        }
        ck(inside && clear, "%dx%d: every control inside the window and off the picture (overlay %d)", w, h, L->overlay);
        /* the Xbox diamond: A bottom, X left, Y top, B right, and the pad's letters on them */
        int jx, jy, sx, sy, yx, yy, mx, my;
        centre(L, TC_JUMP, &jx, &jy); centre(L, TC_SWORD, &sx, &sy); centre(L, TC_COMBO, &yx, &yy); centre(L, TC_MAGIC, &mx, &my);
        ck(jx == yx && sy == my && jy > sy && yy < sy && sx < jx && mx > jx, "%dx%d: the diamond (A JUMP bottom, X ATTACK left, Y SWIPE top, B MAGIC right)", w, h);
        ck(L->c[TC_JUMP].badge == 'A' && L->c[TC_SWORD].badge == 'X' && L->c[TC_COMBO].badge == 'Y' && L->c[TC_MAGIC].badge == 'B' &&
           !strcmp(L->c[TC_SWORD].label, "ATTACK") && !strcmp(L->c[TC_COMBO].label, "SWIPE"), "%dx%d: the labels and the pad letters", w, h);
        ck(touch_hit(L, jx, jy) == TC_JUMP && touch_hit(L, sx, sy) == TC_SWORD && touch_hit(L, yx, yy) == TC_COMBO && touch_hit(L, mx, my) == TC_MAGIC,
           "%dx%d: each face button hits itself", w, h);
        ck(touch_hit(L, jx, sy) == TC_NONE, "%dx%d: the diamond's middle is no button", w, h);
        int gx, gy; centre(L, TC_GEAR, &gx, &gy);
        ck(touch_hit(L, gx, gy) == TC_GEAR && L->c[TC_GEAR].x < L->c[TC_ITEMS].x && L->c[TC_ITEMS].x < L->c[TC_MAP].x &&
           L->c[TC_MAP].x < L->c[TC_SPEED].x && L->c[TC_SPEED].x < L->c[TC_TURBO].x,
           "%dx%d: the system row's order", w, h);
        if (L->portrait && !L->overlay) {
            ck(L->panel && L->stick_cy > (L->panel_y + h) / 2 && jy > L->stick_cy - L->stick_r && L->c[TC_GEAR].y < L->c[TC_ZOOM].y,
               "%dx%d: the system row and strip under the picture, the stick and the diamond low in the panel", w, h);
            ck(L->stick_r >= w * 15 / 100 && L->c[TC_JUMP].w / 2 >= w * 7 / 100, "%dx%d: thumb-sized: stick r %d, buttons r %d", w, h, L->stick_r, L->c[TC_JUMP].w / 2);
            ck(h - (L->c[TC_JUMP].y + L->c[TC_JUMP].h) >= w * 6 / 100, "%dx%d: clear of the gesture bar", w, h);
        }
        if (w == 2400) ck(!L->overlay && L->stick_cx < cx && L->c[TC_GEAR].x + L->c[TC_GEAR].w <= cx && jx > cx + cw && L->c[TC_MAP].x >= cx + cw,
                          "20:9: the left column holds gear, START and the stick, the right one MAP, ZOOM, FF and the diamond");
    }
    /* behaviour */
    Touch t; TouchEvent e; TouchSample sm; int cx, cy, cw, ch, x, y;
    touch_init(&t, TOUCH_ON, -1, -1);
    picture(1080, 2400, &cx, &cy, &cw, &ch);
    touch_set_content(&t, 1080, 2400, cx, cy, cw, ch);
    TouchLayout classic = t.L;
    touch_set_controls(&t, 1);
    ck(tap(&t, TC_ITEMS, &e) == TEV_ITEMS && tap(&t, TC_SPEED, &e) == TEV_ZOOM && tap(&t, TC_GEAR, &e) == TEV_MENU && tap(&t, TC_MAP, &e) == TEV_MAP,
       "START is the items screen (Enter's job), ZOOM zooms, the gear the menu");
    centre(&t.L, TC_ITEMS, &x, &y); touch_finger_down(&t, 7, x, y);
    ck(touch_menu_held(&t), "...START held is the status key, as ENTER was"); touch_finger_up(&t, 7);
    while (touch_next_event(&t, &e)) {}
    centre(&t.L, TC_JUMP, &x, &y);
    touch_finger_down(&t, 3, x, y);
    ck(touch_jump_held(&t) && !(touch_dirs(&t) & DIR_UP), "Modern controls: JUMP is its own input, not Up");
    touch_take(&t, &sm);
    ck(sm.jump == 1 && !(sm.dirs & DIR_UP), "...and the step's sample says jump");
    touch_finger_up(&t, 3);
    touch_take(&t, &sm);
    ck(sm.jump == 0, "...released: no jump");
    touch_finger_down(&t, 4, x, y); touch_finger_up(&t, 4);
    touch_take(&t, &sm);
    ck(sm.jump == 1 && !(sm.dirs & DIR_UP), "a JUMP tap between two steps still counts once (#143's latch)");
    touch_take(&t, &sm);
    ck(sm.jump == 0, "...and only once");
    centre(&t.L, TC_COMBO, &x, &y); touch_finger_down(&t, 5, x, y);
    ck(touch_combo_held(&t) && (touch_dirs(&t) & (DIR_UP | DIR_DOWN)) == (DIR_UP | DIR_DOWN), "SWIPE is the combo (Up+Down, the pulse in autoatk)");
    touch_finger_up(&t, 5);
    touch_set_town(&t, 1);
    ck(!strcmp(t.L.c[TC_JUMP].label, "OK"), "in a town JUMP reads OK");
    touch_set_labels(&t, TL_PICKBACK);
    ck(t.L.c[TC_JUMP].label[0] == 0 && !strcmp(t.L.c[TC_ITEMS].label, "OK"), "the sage's name box: JUMP blank, START reads OK");
    touch_set_labels(&t, TL_CLASSIC); touch_set_town(&t, 0);
    touch_set_dialog(&t, 1);
    ck(!strcmp(t.L.c[TC_ITEMS].label, "OK") && t.L.c[TC_SWORD].badge == 0 && t.L.c[TC_ESC].w == 0, "a dialog: START reads OK, no pad letters, still no ESC");
    touch_set_dialog(&t, 0);
    /* Modern UI alone (Modern controls off): the modern look, JUMP still the original's Up */
    touch_set_controls(&t, 0); touch_set_modern(&t, 1);
    ck(t.style == TST_MODERN && t.L.c[TC_ESC].w == 0, "Modern UI alone: the modern look too");
    centre(&t.L, TC_JUMP, &x, &y); touch_finger_down(&t, 6, x, y);
    ck(!touch_jump_held(&t) && (touch_dirs(&t) & DIR_UP), "...where JUMP is Up, as before");
    touch_finger_up(&t, 6);
    /* both off: exactly the classic overlay */
    touch_set_modern(&t, 0);
    ck(t.style == TST_CLASSIC && !memcmp(&t.L, &classic, sizeof classic), "both off: the classic layout, byte for byte");
    ck(t.L.c[TC_ESC].w > 0 && t.L.c[TC_QSAVE].w > 0 && !strcmp(t.L.c[TC_ITEMS].label, "ENTER"), "...ESC, SAVE, LOAD and ENTER back");
    /* sizes */
    for (int sz = TOUCH_SIZE_MIN; sz <= TOUCH_SIZE_MAX; sz += 50) {
        touch_set_controls(&t, 1); touch_set_size(&t, sz);
        ck(!t.L.overlay && no_overlap(&t.L), "size %d%%: still the panel, nothing overlapping", sz);
    }
}

/* #157: touch.height, five steps from Lowest to Highest, Middle the default */
static int lay_ok(const TouchLayout *L)
{
    if (!no_overlap(L)) return 0;
    for (int i = 0; i < TC_COUNT; i++) {
        const TouchCtl *c = &L->c[i];
        if (c->w <= 0) continue;
        if (c->x < 0 || c->y < 0 || c->x + c->w > L->win_w || c->y + c->h > L->win_h) return 0;
        if (!L->overlay && meets_pic(c, L)) return 0;
    }
    return 1;
}
static int act_top(const TouchLayout *L)
{
    int t = L->c[TC_SWORD].y;
    static const int A[3] = { TC_MAGIC, TC_COMBO, TC_JUMP };
    for (int i = 0; i < 3; i++) if (L->c[A[i]].y < t) t = L->c[A[i]].y;
    return t;
}
static int act_bot(const TouchLayout *L)
{
    int b = 0;
    static const int A[4] = { TC_SWORD, TC_MAGIC, TC_COMBO, TC_JUMP };
    for (int i = 0; i < 4; i++) if (L->c[A[i]].y + L->c[A[i]].h > b) b = L->c[A[i]].y + L->c[A[i]].h;
    return b;
}
static void t_height(void)
{
    printf("touch height    ");
    static const struct { int w, h; } SZ[] = { {1080, 2400}, {390, 844}, {720, 1280}, {1080, 2340}, {2400, 1080}, {844, 390}, {1280, 720} };
    for (int style = TST_CLASSIC; style <= TST_MODERN; style++)
    for (unsigned k = 0; k < sizeof SZ / sizeof SZ[0]; k++) {
        int w = SZ[k].w, h = SZ[k].h, cx, cy, cw, ch;
        picture(w, h, &cx, &cy, &cw, &ch);
        TouchLayout L[TOUCH_HEIGHT_LEVELS], def;
        for (int lv = 0; lv < TOUCH_HEIGHT_LEVELS; lv++) touch_layout_full(&L[lv], w, h, 100, cx, cy, cw, ch, style, lv);
        touch_layout_style(&def, w, h, 100, cx, cy, cw, ch, style);
        const char *sn = style == TST_MODERN ? "modern" : "classic";
        ck(!memcmp(&def, &L[TOUCH_HEIGHT_MIDDLE], sizeof def) && TOUCH_HEIGHT_DEF == TOUCH_HEIGHT_MIDDLE, "%s %dx%d: the default is Middle", sn, w, h);
        int ok = 1, rising = 1, same = 1;
        for (int lv = 0; lv < TOUCH_HEIGHT_LEVELS; lv++) {
            if (!lay_ok(&L[lv]) || L[lv].overlay != L[0].overlay) ok = 0;
            if (lv && L[lv].stick_cy >= L[lv - 1].stick_cy && !L[0].overlay) rising = 0;
            if (L[lv].stick_r != L[0].stick_r || L[lv].c[TC_SWORD].w != L[0].c[TC_SWORD].w || L[lv].stick_cx != L[0].stick_cx ||
                L[lv].c[TC_ZOOM].y != L[0].c[TC_ZOOM].y || L[lv].c[TC_GEAR].y != L[0].c[TC_GEAR].y) same = 0;
            /* the buttons move with the stick: the same lift on both sides */
            if (L[lv].stick_cy - L[0].stick_cy != act_top(&L[lv]) - act_top(&L[0])) same = 0;
        }
        ck(ok, "%s %dx%d: every height lays out inside the window, off the picture, nothing overlapping", sn, w, h);
        ck(same, "%s %dx%d: only the stick and the buttons move, together, at their size", sn, w, h);
        if (L[0].overlay) {
            ck(L[0].stick_cy == L[4].stick_cy, "%s %dx%d: over the picture the height does nothing", sn, w, h);
            continue;
        }
        ck(rising, "%s %dx%d: each step is higher (%d %d %d %d %d)", sn, w, h, L[0].stick_cy, L[1].stick_cy, L[2].stick_cy, L[3].stick_cy, L[4].stick_cy);
        const TouchLayout *lo = &L[0], *hi = &L[4];
        if (lo->portrait) {
            int strip_bot = lo->c[TC_ZOOM].y + lo->c[TC_ZOOM].h;
            ck(hi->stick_cy - hi->stick_r > strip_bot && act_top(hi) > strip_bot, "%s %dx%d: Highest stays under the strip (%d > %d)", sn, w, h, act_top(hi), strip_bot);
            if (style == TST_MODERN) {
                ck(h - act_bot(lo) >= w * 6 / 100 && h - (lo->stick_cy + lo->stick_r) >= w * 6 / 100, "%s %dx%d: Lowest clear of the gesture bar (%d px)", sn, w, h, h - act_bot(lo));
                int panel = h - lo->panel_y;   /* a modern phone (2:1 and taller) has room; a 16:9 one is nearly full already */
                if (h * 10 >= w * 20) ck(lo->stick_cy - L[2].stick_cy >= panel / 10, "%s %dx%d: the default Middle is noticeably higher than #154's (%d px of a %d px panel)", sn, w, h, lo->stick_cy - L[2].stick_cy, panel);
                ck(L[2].stick_cy * 2 == lo->stick_cy + hi->stick_cy || L[2].stick_cy * 2 == lo->stick_cy + hi->stick_cy - 1 ||
                   L[2].stick_cy * 2 == lo->stick_cy + hi->stick_cy + 1, "%s %dx%d: Middle is halfway", sn, w, h);
            } else {
                ck(act_bot(lo) < lo->c[TC_ESC].y && lo->stick_cy + lo->stick_r < lo->c[TC_ESC].y, "%s %dx%d: Lowest stays above the pill row", sn, w, h);
            }
        } else {
            int m = lo->unit / 2;
            ck(lo->stick_cy + lo->stick_r == h - m, "%s %dx%d: Lowest is the bottom of the column, as before", sn, w, h);
            int grid_bot = 0;
            for (int i = 0; i < TC_NSTRIP; i++) { const TouchCtl *c = &hi->c[i == 0 ? TC_ZOOM : TC_KEY0 + i - 1]; if (c->x < cx && c->y + c->h > grid_bot) grid_bot = c->y + c->h; }
            ck(hi->stick_cy - hi->stick_r > grid_bot, "%s %dx%d: Highest keeps the stick under the strip's grid", sn, w, h);
            ck(L[2].stick_cy < lo->stick_cy, "%s %dx%d: Middle lifts them off the bottom (%d px)", sn, w, h, lo->stick_cy - L[2].stick_cy);
        }
    }
    /* the Touch side: Middle out of the box, set live, clamped, kept across a re-layout */
    Touch t; int cx, cy, cw, ch;
    touch_init(&t, TOUCH_ON, -1, -1);
    picture(1080, 2400, &cx, &cy, &cw, &ch);
    touch_set_content(&t, 1080, 2400, cx, cy, cw, ch);
    touch_set_controls(&t, 1);
    ck(t.height == TOUCH_HEIGHT_MIDDLE && t.L.height == TOUCH_HEIGHT_MIDDLE, "touch_init: Middle");
    int mid = t.L.stick_cy;
    touch_set_height(&t, TOUCH_HEIGHT_HIGHEST);
    ck(t.L.stick_cy < mid && t.L.height == TOUCH_HEIGHT_HIGHEST, "touch_set_height re-lays out at once");
    touch_set_height(&t, 99);
    ck(t.height == TOUCH_HEIGHT_HIGHEST, "...clamped high");
    touch_set_height(&t, -5);
    ck(t.height == TOUCH_HEIGHT_LOWEST && t.L.stick_cy > mid, "...and low");
    touch_set_dialog(&t, 1); touch_set_size(&t, 120); touch_set_modern(&t, 1);
    ck(t.L.height == TOUCH_HEIGHT_LOWEST, "...and kept across the other re-layouts");
    int x, y; centre(&t.L, TC_COMBO, &x, &y);
    ck(touch_hit(&t.L, x, y) == TC_COMBO && touch_hit(&t.L, t.L.stick_cx, t.L.stick_cy) == TC_STICK, "...where the controls hit where they are drawn");
    ck(!strcmp(touch_height_name(TOUCH_HEIGHT_MIDDLE), "middle") && touch_height_by_name("highest") == TOUCH_HEIGHT_HIGHEST &&
       touch_height_by_name("1") == TOUCH_HEIGHT_LOW && touch_height_by_name("top") == -1, "the touch.height names");
}

/* #160: touch.pills, the modern pill row at the top of the controls (the default) or the bottom */
static int pills_top(const TouchLayout *L)
{
    static const int P[5] = { TC_GEAR, TC_ITEMS, TC_MAP, TC_SPEED, TC_TURBO };
    int t = L->c[P[0]].y;
    for (int i = 1; i < 5; i++) if (L->c[P[i]].y < t) t = L->c[P[i]].y;
    return t;
}
static int pills_bot(const TouchLayout *L)
{
    static const int P[5] = { TC_GEAR, TC_ITEMS, TC_MAP, TC_SPEED, TC_TURBO };
    int b = 0;
    for (int i = 0; i < 5; i++) if (L->c[P[i]].y + L->c[P[i]].h > b) b = L->c[P[i]].y + L->c[P[i]].h;
    return b;
}
static void t_pills(void)
{
    printf("touch pills     ");
    static const struct { int w, h; } SZ[] = { {1080, 2400}, {390, 844}, {720, 1280}, {1080, 2340}, {1440, 3200}, {2400, 1080}, {844, 390}, {1280, 720}, {2340, 1080} };
    for (unsigned k = 0; k < sizeof SZ / sizeof SZ[0]; k++) {
        int w = SZ[k].w, h = SZ[k].h, cx, cy, cw, ch;
        picture(w, h, &cx, &cy, &cw, &ch);
        for (int sz = TOUCH_SIZE_MIN; sz <= TOUCH_SIZE_MAX; sz += 50) {
            TouchLayout T[TOUCH_HEIGHT_LEVELS], B[TOUCH_HEIGHT_LEVELS], def, cl, clb;
            int ok = 1, clear = 1, rising = 1, same = 1, under = 1, fixed = 1;
            for (int lv = 0; lv < TOUCH_HEIGHT_LEVELS; lv++) {
                touch_layout_pills(&T[lv], w, h, sz, cx, cy, cw, ch, TST_MODERN, lv, TOUCH_PILLS_TOP);
                touch_layout_pills(&B[lv], w, h, sz, cx, cy, cw, ch, TST_MODERN, lv, TOUCH_PILLS_BOTTOM);
                touch_layout_full(&def, w, h, sz, cx, cy, cw, ch, TST_MODERN, lv);
                if (memcmp(&def, &T[lv], sizeof def)) same = 0;          /* Top is #154 / #157's layout, unchanged */
                const TouchLayout *b = &B[lv];
                if (b->overlay != T[lv].overlay) ok = 0;
                if (b->overlay) {                                        /* over the picture: the overlay as it was */
                    TouchLayout bt = *b; bt.pills = T[lv].pills;
                    if (memcmp(&bt, &T[lv], sizeof bt)) fixed = 0;
                    continue;
                }
                if (!lay_ok(b)) ok = 0;
                int sbot = b->stick_cy + b->stick_r, abot = act_bot(b), ptop = pills_top(b);
                if (sbot >= ptop && b->portrait) clear = 0;              /* portrait: everything above the row */
                if (!b->portrait) {                                      /* landscape: each column's pills under its controls */
                    if (sbot > b->c[TC_GEAR].y || abot > b->c[TC_MAP].y || pills_bot(b) != h - b->unit / 2) clear = 0;
                    if (b->c[TC_GEAR].x + b->c[TC_GEAR].w > cx || b->c[TC_MAP].x < cx + cw) clear = 0;
                }
                if (abot >= ptop && b->portrait) clear = 0;
                if (lv && b->stick_cy >= B[lv - 1].stick_cy) rising = 0;
                if (b->portrait) {
                    int strip_bot = b->c[TC_ZOOM].y + b->c[TC_ZOOM].h;
                    if (b->c[TC_ZOOM].y >= ptop || b->stick_cy - b->stick_r <= strip_bot || act_top(b) <= strip_bot) under = 0;
                    if (h - pills_bot(b) < w * 6 / 100) clear = 0;      /* clear of the gesture bar */
                }
            }
            ck(same, "%dx%d %d%%: Top is the layout as it was", w, h, sz);
            ck(ok, "%dx%d %d%%: Bottom lays out at every height inside the window, off the picture, nothing overlapping (or over it where Top is)", w, h, sz);
            if (B[0].overlay) { ck(fixed, "%dx%d %d%%: over the picture the setting does nothing", w, h, sz); continue; }
            ck(clear, "%dx%d %d%%: Bottom puts the row under the stick and the diamond, clear of the gesture bar", w, h, sz);
            ck(rising, "%dx%d %d%%: each height step is still higher", w, h, sz);
            if (B[0].portrait) {
                ck(under, "%dx%d %d%%: the strip stays under the picture, the controls between it and the row", w, h, sz);
                ck(pills_top(&B[2]) > pills_top(&T[2]) && B[2].c[TC_ZOOM].y < T[2].c[TC_ZOOM].y, "%dx%d %d%%: the row went down, the strip up", w, h, sz);
            } else {
                ck(pills_top(&B[2]) > B[2].stick_cy && pills_top(&T[2]) < T[2].stick_cy, "%dx%d %d%%: landscape: the pills went from above the stick to under it", w, h, sz);
            }
            /* the classic look keeps its own rows */
            touch_layout_pills(&cl, w, h, sz, cx, cy, cw, ch, TST_CLASSIC, 2, TOUCH_PILLS_TOP);
            touch_layout_pills(&clb, w, h, sz, cx, cy, cw, ch, TST_CLASSIC, 2, TOUCH_PILLS_BOTTOM);
            clb.pills = cl.pills;
            ck(!memcmp(&cl, &clb, sizeof cl), "%dx%d %d%%: the classic look ignores it", w, h, sz);
        }
    }
    /* the Touch side: Top out of the box, set live, kept across the other re-layouts, hits where drawn */
    Touch t; int cx, cy, cw, ch;
    touch_init(&t, TOUCH_ON, -1, -1);
    picture(1080, 2400, &cx, &cy, &cw, &ch);
    touch_set_content(&t, 1080, 2400, cx, cy, cw, ch);
    touch_set_controls(&t, 1);
    ck(t.pills == TOUCH_PILLS_TOP && t.L.pills == TOUCH_PILLS_TOP, "touch_init: Top");
    int top_y = t.L.c[TC_GEAR].y;
    touch_set_pills(&t, TOUCH_PILLS_BOTTOM);
    ck(t.L.pills == TOUCH_PILLS_BOTTOM && t.L.c[TC_GEAR].y > top_y + 1000, "touch_set_pills re-lays out at once");
    touch_set_height(&t, TOUCH_HEIGHT_HIGH); touch_set_size(&t, 120); touch_set_modern(&t, 1); touch_set_dialog(&t, 1);
    ck(t.L.pills == TOUCH_PILLS_BOTTOM, "...and is kept across the other re-layouts");
    int x, y; centre(&t.L, TC_GEAR, &x, &y);
    ck(touch_hit(&t.L, x, y) == TC_GEAR, "...the gear hits where it is drawn");
    touch_set_pills(&t, 7);
    ck(t.pills == TOUCH_PILLS_TOP, "...anything else is Top");
    ck(!strcmp(touch_pills_name(TOUCH_PILLS_BOTTOM), "bottom") && !strcmp(touch_pills_name(TOUCH_PILLS_TOP), "top") &&
       touch_pills_by_name("bottom") == TOUCH_PILLS_BOTTOM && touch_pills_by_name("top") == TOUCH_PILLS_TOP && touch_pills_by_name("low") == -1,
       "the touch.pills names");
}

static void t_visibility(void)
{
    printf("auto / on / off ");
    Touch t;
    int x, y;
    ck(touch_mode_by_name("auto") == TOUCH_AUTO && touch_mode_by_name("on") == TOUCH_ON && touch_mode_by_name("off") == TOUCH_OFF
       && touch_mode_by_name("maybe") < 0, "--touch spellings");
    touch_init(&t, TOUCH_AUTO, -1, -1);
    touch_resize(&t, 1280, 720);
    ck(!touch_visible(&t), "auto starts hidden");
    touch_note_other_input(&t);
    ck(!touch_visible(&t), "...keyboard use while hidden changes nothing");
    centre(&t.L, TC_SWORD, &x, &y);
    touch_finger_down(&t, 1, x, y);
    ck(touch_visible(&t) && touch_buttons(&t) == 1, "the first touch shows it (and the touch counts)");
    touch_note_other_input(&t);
    ck(!touch_visible(&t) && touch_buttons(&t) == 0 && touch_dirs(&t) == 0, "keyboard/controller use hides it and releases every finger");
    touch_finger_down(&t, 2, x, y);
    ck(touch_visible(&t), "a later touch brings it back");

    touch_init(&t, TOUCH_ON, -1, -1);
    touch_resize(&t, 1280, 720);
    ck(touch_visible(&t), "on starts shown");
    touch_note_other_input(&t);
    ck(touch_visible(&t), "...and keyboard use does not hide it");

    touch_init(&t, TOUCH_OFF, -1, -1);
    touch_resize(&t, 1280, 720);
    centre(&t.L, TC_SWORD, &x, &y);
    touch_finger_down(&t, 1, x, y);
    ck(!touch_visible(&t) && touch_buttons(&t) == 0, "off ignores touches");

    touch_init(&t, TOUCH_AUTO, 9999, 3);
    ck(t.size == TOUCH_SIZE_MAX && t.opacity == TOUCH_OPACITY_MIN, "size and opacity clamp (%d, %d)", t.size, t.opacity);
    touch_init(&t, TOUCH_AUTO, -1, -1);
    ck(t.size == 100 && t.opacity == 50, "defaults 100%% size, 50%% opacity");
}

/* ------------------------------------------------------- the overlay shot */
#ifdef HAVE_SDL
#include <SDL.h>
#include "present.h"
#include "png.h"

static uint8_t *load_ppm(const char *path, int *w, int *h)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    int mx;
    if (fscanf(f, "P6 %d %d %d", w, h, &mx) != 3 || mx != 255) { fclose(f); return NULL; }
    fgetc(f);
    uint8_t *p = malloc((size_t)*w * *h * 3);
    if (fread(p, 3, (size_t)*w * *h, f) != (size_t)*w * *h) { free(p); p = NULL; }
    fclose(f);
    return p;
}

/* one overlay shot: returns 1 when the renderer is not there */
static int one_shot(const char *dir, const uint8_t *rgb, int sw, int sh, const char *name, int w, int h, int modern, int keys, int labels, int mctl, int height, int pills)
{
        present_set_portrait_top(1);
        SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer *ren = SDL_CreateSoftwareRenderer(surf);
        if (!surf || !ren) { printf("  software renderer unavailable: skipping the shot\n"); return 1; }
        SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, sw, sh);
        SDL_UpdateTexture(tex, NULL, rgb, sw * 3);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        present_render(ren, tex, sw, sh, sw, sh * 6 / 5, FILTER_SMOOTH);

        Touch t;
        touch_init(&t, TOUCH_ON, -1, -1);
        touch_set_height(&t, height);
        touch_set_pills(&t, pills);
        { int cx, cy, cw, ch; picture(w, h, &cx, &cy, &cw, &ch); touch_set_content(&t, w, h, cx, cy, cw, ch); }
        touch_set_controls(&t, mctl);
        touch_set_modern(&t, modern); touch_set_keys(&t, keys);
        touch_set_dialog(&t, keys == TK_YN || labels == TL_OKBACK); touch_set_labels(&t, labels);
        int x, y;
        /* a thumb pushing up-right on the stick, sword held: shows the pressed look */
        touch_finger_down(&t, 1, t.L.stick_cx, t.L.stick_cy);
        touch_finger_move(&t, 1, t.L.stick_cx + t.L.stick_r * 3 / 4, t.L.stick_cy - t.L.stick_r * 3 / 4);
        centre(&t.L, TC_SWORD, &x, &y);
        touch_finger_down(&t, 2, x, y);
        touch_draw(&t, ren);
        SDL_RenderPresent(ren);

        uint8_t *out = malloc((size_t)w * h * 3);
        SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGB24, out, w * 3);
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, name);
        int rc = png_write_rgb(path, out, w, h);
        printf("  wrote %s (%dx%d)%s\n", path, w, h, rc ? " FAILED" : "");
        if (rc) failures++;
        free(out);
        touch_shutdown(&t);
        SDL_DestroyTexture(tex);
        present_shutdown();
        SDL_DestroyRenderer(ren);
        SDL_FreeSurface(surf);
        return 0;
}

static int shot(const char *dir, const char *ppm)
{
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 0);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { printf("  no SDL video (%s): skipping the shot\n", SDL_GetError()); return 0; }
    int sw = 320, sh = 200;
    uint8_t *rgb = ppm ? load_ppm(ppm, &sw, &sh) : NULL;
    if (!rgb) {
        sw = 320; sh = 200;
        rgb = malloc((size_t)sw * sh * 3);
        for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) {
            uint8_t *p = rgb + ((size_t)y * sw + x) * 3;
            p[0] = (uint8_t)(x * 255 / sw); p[1] = (uint8_t)(y * 255 / sh); p[2] = 120;
        }
    }
    static const struct { const char *name; int w, h, modern, keys, labels; } shots[] = {
        { "overlay_landscape_16x9.png", 1280, 720, 0, 0, 0 }, { "overlay_landscape_20x9.png", 1200, 540, 0, 0, 0 },
        { "overlay_portrait.png", 390, 844, 0, 0, 0 }, { "overlay_tablet_4x3.png", 1024, 768, 0, 0, 0 },
        { "overlay_phone_sideways.png", 844, 390, 0, 0, 0 },
        { "overlay_phone_1080x2400.png", 1080, 2400, 0, 0, 0 }, { "overlay_phone_2400x1080.png", 2400, 1080, 0, 0, 0 },
        /* Modern UI (#145): the speed strip, a Y / N prompt, a name box */
        { "modern_phone_1080x2400.png", 1080, 2400, 1, 0, 0 }, { "modern_phone_2400x1080.png", 2400, 1080, 1, 0, 0 },
        { "modern_yn_1080x2400.png", 1080, 2400, 1, TK_YN, 0 }, { "modern_yn_2400x1080.png", 2400, 1080, 1, TK_YN, 0 },
        { "modern_name_1080x2400.png", 1080, 2400, 1, TK_DIGITS | TK_YN, 0 }, { "modern_portrait.png", 390, 844, 1, 0, 0 },
        /* #152 step 2: the prompts' labels and the sage's NEW */
        { "modern_yesno_1080x2400.png", 1080, 2400, 1, TK_YN, TL_YESNO }, { "modern_okback_2400x1080.png", 2400, 1080, 1, TK_DIGITS, TL_OKBACK },
        { "modern_sage_1080x2400.png", 1080, 2400, 1, TK_NEW, TL_PICKBACK }, { "modern_sage_2400x1080.png", 2400, 1080, 1, TK_NEW, TL_PICKBACK } };
    for (unsigned s = 0; s < sizeof shots / sizeof shots[0]; s++)
        if (one_shot(dir, rgb, sw, sh, shots[s].name, shots[s].w, shots[s].h, shots[s].modern, shots[s].keys, shots[s].labels, 0, TOUCH_HEIGHT_DEF, TOUCH_PILLS_TOP)) return 0;
    /* #157: every height, both looks, a phone upright and sideways */
    static const struct { const char *o; int w, h; } OR[] = { { "portrait", 1080, 2400 }, { "landscape", 2400, 1080 } };
    for (int look = 0; look < 2; look++)
        for (unsigned o = 0; o < 2; o++)
            for (int lv = 0; lv < TOUCH_HEIGHT_LEVELS; lv++) {
                char name[96];
                snprintf(name, sizeof name, "height_%s_%s_%d-%s.png", look ? "modern" : "classic", OR[o].o, lv, touch_height_name(lv));
                if (one_shot(dir, rgb, sw, sh, name, OR[o].w, OR[o].h, look, 0, 0, look, lv, TOUCH_PILLS_TOP)) return 0;   /* modern: Modern UI + controls, Android's defaults */
            }
    /* #160: the modern pill row at the top and the bottom, at Low, Middle and High */
    for (unsigned o = 0; o < 2; o++)
        for (int p = 0; p < 2; p++)
            for (int lv = TOUCH_HEIGHT_LOW; lv <= TOUCH_HEIGHT_HIGH; lv++) {
                char name[96];
                snprintf(name, sizeof name, "pills_%s_%s_%d-%s.png", touch_pills_name(p), OR[o].o, lv, touch_height_name(lv));
                if (one_shot(dir, rgb, sw, sh, name, OR[o].w, OR[o].h, 1, 0, 0, 1, lv, p)) return 0;
            }
    free(rgb);
    SDL_Quit();
    return 0;
}
#endif

int main(int argc, char **argv)
{
    t_layout();     printf("ok\n");
    t_layout_in();  printf("ok\n");
    t_hit();        printf("ok\n");
    t_stick();      printf("ok\n");
    t_fingers();    printf("ok\n");
    t_latch();      printf("ok\n");
    t_events();     printf("ok\n");
    t_modern();     printf("ok\n");
    t_controls();   printf("ok\n");
    t_height();     printf("ok\n");
    t_pills();      printf("ok\n");
    t_visibility(); printf("ok\n");
    printf("%d checks, %d failures\n", checks, failures);
    if (argc >= 3 && !strcmp(argv[1], "--shot")) {
#ifdef HAVE_SDL
        shot(argv[2], argc > 3 ? argv[3] : NULL);
#else
        printf("built without SDL2: no overlay shot\n");
#endif
    }
    return failures != 0;
}
