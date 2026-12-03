/* touch.h — on-screen touch controls drawn by the port itself (issue #54,
 * restyled for #139 step 2).
 *
 * Two halves.  The first is pure C with no SDL: the layout (where each control
 * sits for a given window size), the hit-test, the joystick's direction zones,
 * and the multi-finger state machine that binds every finger to the control it
 * started on.  test_touch.c exercises it without a window.  The second half
 * (HAVE_SDL) turns SDL_FINGER* events into calls on the first and draws the
 * overlay with SDL_Render primitives after the presented frame.
 *
 * The look and the arrangement are the shipped Android / wasm apps'
 * (zeliard-android TouchOverlayView.kt, the zeliard-wasm page): in portrait the
 * game sits at the top and a navy panel below holds a strip of Z 1..9 Y N (under
 * Modern UI, #152 / #145, the game speed's - SPEED n + instead, and the digits or
 * Y / N only while the game prompts for them), a
 * movement stick on the left (left/right walk, up jumps, down kneels, the
 * diagonals jump-walk), round action buttons on the right (SWORD crimson,
 * MAGIC teal, the gold combo "UP+DOWN + SWORD", JUMP green) and a bottom row
 * of pills: gear (the in-game menu), ESC, SAVE, LOAD, MAP, SPD (the F9 speed
 * dialog), ENTER (items) and FF (held: fast-forward).  In landscape the same
 * controls go into the pillarbox columns beside the picture, or over it when
 * there is no room, drawn at the opacity setting.
 *
 * The result goes down the same paths keyboard and controller use: direction
 * bits, button bits, the held menu bit, and one-shot events (pause, the menu,
 * the map, quick save/load, typed characters).  Nothing here touches the
 * engine. */
#ifndef ZEL_TOUCH_H
#define ZEL_TOUCH_H
#include <stdint.h>

enum {                                   /* control ids; TC_NONE = nothing there */
    TC_NONE = -1,
    TC_STICK = 0, TC_SWORD, TC_MAGIC, TC_COMBO, TC_JUMP,
    /* the pill row, in this order left to right */
    TC_GEAR, TC_ESC, TC_QSAVE, TC_QLOAD, TC_MAP, TC_SPEED, TC_ITEMS,
    TC_TURBO,                            /* FF, held: fast-forward (host feature) */
    TC_ZOOM,                             /* the strip's Z: the zoom key */
    TC_KEY0,                             /* TC_KEY0 + i: i = 0..8 -> '1'..'9', 9 -> 'Y', 10 -> 'N' */
    TC_NKEYS = 11,
    /* Modern UI (#145): the strip outside a prompt, laid over the cells of Z and the digits:
     * - (one F9 digit slower), the speed shown, + (faster) */
    TC_SPDDN = TC_KEY0 + TC_NKEYS, TC_SPDVAL, TC_SPDUP,
    TC_COUNT
};
#define TC_PILL0  TC_GEAR                /* the pills: TC_PILL0 .. TC_PILL0 + TC_NPILLS - 1 */
#define TC_NPILLS 8
#define TC_NSTRIP (1 + TC_NKEYS)         /* Z + 1..9 Y N: the strip's cells */

enum { TSH_CIRCLE = 0, TSH_RECT };
enum { TI_NONE = 0, TI_GEAR, TI_FF, TI_UPDOWN };   /* drawn icons */

typedef struct {
    int  shape;                          /* TSH_* */
    int  x, y, w, h;                     /* bounding box, window pixels */
    char label[8];
    char sub[8];                         /* a second, smaller line (the combo's "SWORD") */
    int  icon;                           /* TI_*: drawn before / instead of the label */
    int  over;                           /* overlaps the game picture */
    char badge;                          /* #154 modern style: the pad's face button (A / B / X / Y), drawn small under the label */
} TouchCtl;

/* #154: the two looks.  TST_CLASSIC is the #139 overlay, unchanged (both toggles off).  TST_MODERN
 * (Modern UI or Modern controls on) is the redesign: no ESC, ENTER, SAVE, LOAD or SPD pills; a
 * small system row of gear + START (the items screen, ENTER's old job) and MAP, ZOOM, FF; the face
 * buttons as an Xbox diamond -- A (bottom) JUMP, X (left) ATTACK, Y (top) SWIPE, B (right) MAGIC. */
enum { TST_CLASSIC = 0, TST_MODERN };

typedef struct {
    int style;                           /* TST_*: set by the caller before touch_layout_style() */
    int win_w, win_h, portrait;
    int cx, cy, cw, ch;                  /* where the game picture is drawn */
    int overlay;                         /* 1: no free space, the controls sit over the picture */
    int panel;                           /* portrait: the controls own the panel below the picture (drawn opaque) */
    int panel_y;                         /* ...which starts here */
    int unit;                            /* the size everything is a multiple of */
    int height;                          /* #157 TOUCH_HEIGHT_*: how high the stick and the buttons sit */
    int pills;                           /* #160 TOUCH_PILLS_*: the modern pill row at the top of the controls or the bottom */
    int stick_cx, stick_cy, stick_r;     /* the joystick base; its hit zone is larger */
    TouchCtl c[TC_COUNT];
} TouchLayout;

#define TOUCH_SIZE_MIN 50                /* touch.size, percent */
#define TOUCH_SIZE_MAX 200
#define TOUCH_OPACITY_MIN 10             /* touch.opacity, percent */
#define TOUCH_OPACITY_MAX 100
/* #157 touch.height: how high the stick and the face buttons sit, in five steps.  Portrait: from just
 * above the bottom (Lowest, where #154 put the Modern diamond; clear of the gesture bar) to just under
 * the strip (Highest); Middle is the default (for the Modern look halfway, for the classic look the
 * place they always had).  Landscape, beside the picture: from the bottom of the columns (Lowest) up
 * to just under the strip's grid / the pills; Middle lifts them half of that.  Over the picture
 * (no room beside it) the setting does nothing. */
enum { TOUCH_HEIGHT_LOWEST = 0, TOUCH_HEIGHT_LOW, TOUCH_HEIGHT_MIDDLE, TOUCH_HEIGHT_HIGH, TOUCH_HEIGHT_HIGHEST, TOUCH_HEIGHT_LEVELS };
#define TOUCH_HEIGHT_DEF TOUCH_HEIGHT_MIDDLE
/* #160 touch.pills: where the modern look's pill row (gear, START, MAP, ZOOM, FF) sits.  Top (the default)
 * is #154's place: portrait right under the picture, landscape at the top of the two columns.  Bottom:
 * portrait at the foot of the screen, clear of the gesture bar (the strip stays under the picture, the
 * stick and the diamond re-flow between the two, Lowest just above the pills); landscape at the foot of
 * each column (gear + START under the stick, MAP ZOOM FF under the diamond), the stick, the diamond and
 * the strip's grid moved up by the row.  The classic look keeps its own rows (its portrait pills are at
 * the bottom already), and over the picture (no room beside it) the setting does nothing. */
enum { TOUCH_PILLS_TOP = 0, TOUCH_PILLS_BOTTOM };

/* Lay the controls out for a w x h window.  `size_pct` scales every control
 * (100 = default), clamped to the allowed range. */
void touch_layout(TouchLayout *L, int w, int h, int size_pct);
/* The same, knowing where the game picture is drawn (cx, cy, cw, ch; present.c's
 * content rect).  Controls go into the free space round the picture: in
 * portrait below it (digits and menu keys right under the picture, stick and
 * buttons at the bottom), in landscape into the pillarbox columns (digits and
 * menu keys above the stick / buttons) when those are wide enough.  When the
 * space is not there they overlay the picture and `overlay` is set. */
void touch_layout_in(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch);
/* The same in a given look (TST_*); touch_layout_in is TST_CLASSIC. */
void touch_layout_style(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch, int style);
/* The same at a height (TOUCH_HEIGHT_*, #157); touch_layout_style is TOUCH_HEIGHT_DEF. */
void touch_layout_full(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch, int style, int height);
/* The same with the pill row's place (TOUCH_PILLS_*, #160); touch_layout_full is TOUCH_PILLS_TOP. */
void touch_layout_pills(TouchLayout *L, int w, int h, int size_pct, int cx, int cy, int cw, int ch, int style, int height, int pills);
/* Is control `id` part of this look (TST_MODERN drops ESC, SAVE, LOAD)? */
int  touch_ctl_in_style(int style, int id);
/* A window pixel -> the fw x fh game frame under the picture; 0 when it is outside. */
int  touch_to_frame(const TouchLayout *L, int x, int y, int fw, int fh, int *fx, int *fy);

/* Which control is under window pixel (x, y)?  TC_NONE when none.  The stick's
 * zone reaches past its drawn ring so a thumb that starts slightly off still
 * grabs it. */
int  touch_hit(const TouchLayout *L, int x, int y);

/* The joystick's direction for a finger at offset (dx, dy) from the base
 * centre, radius `r`: DIR_* bits (physics.h).  Inside the dead zone nothing;
 * outside it eight 45-degree sectors, so the four diagonals set two bits
 * (up+right and up+left are the jump-walks). */
int  touch_stick_dirs(int dx, int dy, int r);

/* ---------------------------------------------------------------- state */
enum { TOUCH_AUTO = 0, TOUCH_ON, TOUCH_OFF };   /* --touch auto|on|off */
int  touch_mode_by_name(const char *s);         /* -1 unknown */
const char *touch_mode_name(int mode);          /* "auto" / "on" / "off" (the ini spelling) */

/* TEV_TAP: a finger came down on no control (x, y = window pixel) */
enum { TEV_NONE = 0, TEV_ESC, TEV_ITEMS, TEV_QSAVE, TEV_QLOAD, TEV_CHAR, TEV_TAP,
       TEV_MENU, TEV_MAP, TEV_SPEED, TEV_ZOOM,
       TEV_SPEED_DN, TEV_SPEED_UP,             /* Modern UI (#145): the strip's - / + */
       TEV_NEWNAME };                          /* Modern UI (#152): the strip's NEW, the sage's default name */
enum { TK_DIGITS = 1, TK_YN = 2,         /* touch_set_keys: what a prompt reads */
       TK_NEW = 4 };                     /* ...one wide NEW key (TEV_NEWNAME), alone */
/* touch_set_labels: what SWORD / MAGIC (and the dialog's OK / CANCEL pills) say under Modern UI (#152) */
enum { TL_CLASSIC = 0,                   /* as before: in a dialog PICK / DEL */
       TL_YESNO,                         /* Sure?(Y/N): YES / NO */
       TL_OKBACK,                        /* a list or a digit: OK / BACK */
       TL_PICKBACK };                    /* the sage's name box (not a dialog): PICK / BACK, ENTER reads OK */
typedef struct { int kind; char ch; int x, y; } TouchEvent;

#define TOUCH_MAX_FINGERS 10
#define TOUCH_EVQ 16
typedef struct {
    int       active;
    long long id;
    int       ctl;                       /* the control it began on, for good */
    int       x, y;                      /* last position, window pixels */
} TouchFinger;

typedef struct {
    TouchLayout L;
    TouchFinger f[TOUCH_MAX_FINGERS];
    TouchEvent  ev[TOUCH_EVQ];
    int         nev;
    int         mode;                    /* TOUCH_AUTO / ON / OFF */
    int         visible;                 /* shown (and listening) right now */
    int         size, opacity;           /* percent */
    int         height;                  /* #157 TOUCH_HEIGHT_* */
    int         pills;                   /* #160 TOUCH_PILLS_* */
    int         dialog;                  /* a dialog (F7 restore) owns the screen: relabelled buttons */
    unsigned    presses;                 /* fingers that came down on a control, ever (the host's haptic tick) */
    int         zoom_lit;                /* the Z key shows the zoom is on (drawing only) */
    int         modern;                  /* Modern UI (#152): the strip below, the SPD pill is ZOOM */
    int         keys;                    /* ...TK_* the game is prompting for right now (0: none) */
    int         labels;                  /* ...TL_*: what SWORD / MAGIC do in the prompt that is up */
    int         speed_digit;             /* ...the speed the strip shows, the F9 digit 0..9 */
    int         mctl;                    /* #154 Modern controls: JUMP is its own input (touch_jump_held), not Up */
    int         style;                   /* #154 TST_*: TST_MODERN while Modern UI or Modern controls is on */
    int         speed_strip;             /* #154 the - SPEED n + strip in normal play (Modern UI; off by default) */
    int         town;                    /* #154 a town (Modern controls: JUMP reads OK there) */
    void       *cache;                   /* SDL: an SDL_Texture * holding the drawn controls, redrawn only */
    int         cache_sig[20];           /* ...when this signature of what they show changes */
    /* #143: what was pressed since the last touch_take().  The game reads the controls once a step (~67-84 ms) and a
     * level read there loses a tap that starts and ends in between; these remember it until the step has seen it. */
    uint8_t     latch_btns;              /* sword / magic bits pressed (the engine's button byte) */
    uint8_t     latch_dirs;              /* JUMP (UP) / COMBO (UP+DOWN) pressed */
    uint8_t     latch_stick;             /* stick directions newly pushed (an edge, not the level) */
    uint8_t     stick_now;               /* ...against the stick's level at its last move */
    int         latch_sword, latch_combo;
    int         latch_jump;              /* #154: JUMP pressed (Modern controls) */
} Touch;

/* size_pct / opacity_pct < 0 take the defaults (100 / 50). */
void touch_init(Touch *t, int mode, int size_pct, int opacity_pct);
/* Re-lay out for a new window size (cheap when unchanged). */
void touch_resize(Touch *t, int w, int h);
int  touch_visible(const Touch *t);
/* Tell it the window size and where the game picture is (window pixels); re-lays out on a change. */
void touch_set_content(Touch *t, int w, int h, int cx, int cy, int cw, int ch);
/* #139, the in-game menu's Controls page: change the mode / size / opacity live
 * (clamped like touch_init), and let go of every finger (the menu took over). */
void touch_set_mode(Touch *t, int mode);
void touch_set_size(Touch *t, int size_pct);
void touch_set_opacity(Touch *t, int opacity_pct);
/* #157: the height (TOUCH_HEIGHT_*, clamped), re-laid out at once; touch.height's names, "lowest" ..
 * "highest" (a digit 0..4 is read too; -1 unknown) */
void touch_set_height(Touch *t, int level);
const char *touch_height_name(int level);
int  touch_height_by_name(const char *s);
/* #160: the pill row's place (TOUCH_PILLS_*), re-laid out at once; touch.pills's names, "top" / "bottom" (-1 unknown) */
void touch_set_pills(Touch *t, int where);
const char *touch_pills_name(int where);
int  touch_pills_by_name(const char *s);
void touch_release(Touch *t);
/* Dialog mode: Esc/Items/Sword/Magic read CANCEL/OK/PICK/DEL. */
void touch_set_dialog(Touch *t, int on);
/* Light the Z key (the zoom is on). */
void touch_set_zoom_lit(Touch *t, int on);
/* Modern UI (#152; the speed and the strip, #145).  Off: the strip is Z 1..9 Y N and SPD opens the
 * F9 dialog, as before.  On: no Z, digits or Y / N in normal play; the strip is - SPEED n +
 * (TEV_SPEED_DN / TEV_SPEED_UP; the number itself does nothing), and the SPD pill reads ZOOM
 * (TEV_ZOOM).  While the game prompts, touch_set_keys() says for what: TK_YN alone gives two big
 * Y and N keys, TK_DIGITS the digits 1..9 in their cells (with Y and N when TK_YN is set too).
 * A dialog that reads no keys (dialog mode, keys 0) leaves the strip empty.  touch_layout()
 * itself always lays out Z and the digits; these only regroup those cells. */
void touch_set_modern(Touch *t, int on);
void touch_set_keys(Touch *t, int keys);
/* TK_NEW alone: one wide NEW key over the strip (TEV_NEWNAME).  touch_set_labels (Modern UI's
 * prompts, #152): TL_YESNO / TL_OKBACK relabel a dialog's SWORD / MAGIC, TL_PICKBACK relabels
 * SWORD / MAGIC / ENTER outside one (the sage's name box); TL_CLASSIC is the old labels. */
void touch_set_labels(Touch *t, int style);
void touch_set_speed(Touch *t, int digit);
/* #154.  touch_set_controls: Modern controls on / off (JUMP its own input; with Modern UI it also
 * picks the modern look).  touch_set_speed_strip: the speed strip in normal play under Modern UI
 * (hidden by default; the menu's Speed buttons row).  touch_set_town: in a town JUMP reads OK
 * (Modern controls only; main.c turns it into the sword bit, autoatk.h ctl_jump). */
void touch_set_controls(Touch *t, int on);
void touch_set_speed_strip(Touch *t, int on);
void touch_set_town(Touch *t, int on);

/* A finger touched down / moved / lifted at window pixel (x, y).  Ignored while
 * the overlay is hidden in `off`.  In `auto` the first touch shows it. */
void touch_finger_down(Touch *t, long long id, int x, int y);
void touch_finger_move(Touch *t, long long id, int x, int y);
void touch_finger_up(Touch *t, long long id);
/* Keyboard or controller used: in `auto` this hides the overlay and releases
 * every finger. */
void touch_note_other_input(Touch *t);

/* Polled, like the keyboard: DIR_* bits, the sword/magic bits (1 = sword,
 * 2 = magic, as the engine's button byte), and whether Items is held.  The
 * combo button holds UP and DOWN; its sword pulse is the shared per-frame
 * state machine in autoatk.h (main.c feeds touch_combo_held() to it). */
uint8_t touch_dirs(const Touch *t);
uint8_t touch_buttons(const Touch *t);
int     touch_sword_held(const Touch *t);            /* SWORD is down: in a cavern main.c makes it the auto-fire (S) */
int     touch_combo_held(const Touch *t);            /* the COMBO button is down: main.c runs autoatk.h on it */
int     touch_jump_held(const Touch *t);             /* #154: JUMP is down under Modern controls (0 otherwise: it is Up) */
int     touch_menu_held(const Touch *t);
int     touch_turbo_held(const Touch *t);            /* the TURBO button is down */
int     touch_ctl_down(const Touch *t, int ctl);     /* is a finger on it? */
/* #143: the once-a-step read.  Each field is the level (as the calls above) OR anything pressed since the previous
 * take, so a tap shorter than a step counts once; the take clears that memory.  A hold reads exactly as the level
 * does: the stick's remembered directions only count when the stick is neutral at the take (a flick), so a held
 * stick that wobbles still steers where it points.  `s` NULL only forgets (a dialog / pause took the fingers). */
typedef struct { uint8_t dirs, buttons; int sword, combo, jump; } TouchSample;   /* jump: #154, Modern controls only */
void    touch_take(Touch *t, TouchSample *s);
/* The joystick knob position (window pixels), clamped to the ring; the base
 * centre when no finger holds the stick. */
void    touch_knob(const Touch *t, int *x, int *y);

/* Pop the next one-shot event; 0 when none. */
int  touch_next_event(Touch *t, TouchEvent *e);

#ifdef HAVE_SDL
#include <SDL.h>
/* Feed an SDL event; `out_w`/`out_h` is the renderer's output size.  Returns 1
 * when it was a finger event. */
int  touch_handle_sdl(Touch *t, const SDL_Event *e, int out_w, int out_h);
/* Draw the overlay over whatever is already rendered: opaque on the portrait
 * panel, at the opacity setting elsewhere. */
void touch_draw(Touch *t, SDL_Renderer *ren);
/* Free the cached texture (before the renderer goes). */
void touch_shutdown(Touch *t);
#endif
/* The renderer lost its targets (Android context loss): redraw the cache. */
void touch_invalidate(Touch *t);
#ifdef HAVE_SDL
#endif

#endif
