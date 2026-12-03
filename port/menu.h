/* menu.h -- the in-game menu (issue #139 step 1): the model and its layout.
 *
 * Two halves, split like touch.c.  This one is pure C with no SDL: a fixed
 * tree of pages and items (actions, toggles, choices, sliders, submenus, back),
 * the navigation (up / down / left / right / confirm / back) and the layout
 * (where the panel and each row sit for a window size, in either of the two
 * layouts) with its hit-test.  test_config.c exercises it without a window.
 * The SDL half (menu_sdl.c) draws it over the paused game picture and turns
 * keyboard, controller, mouse and touch events into the calls below.
 *
 * The model owns no settings.  Every row reads and writes through a MenuHost
 * the front end supplies (main.c), whose setters are the very functions the
 * hotkeys call (F3 cycles the filter, Z the zoom, T the smooth mode, F1/F2 the
 * audio ...), so a change takes effect live and reaches zeliard.ini exactly the
 * way a hotkey's does.  Nothing here touches the engine; the menu is never up
 * under --trace, --headless or the harness (they have no window to pause).
 *
 * Platform flags pick the rows: the desktop layout gets Fullscreen and a key
 * reference generated from the live bindings, the mobile layout gets the touch
 * controls' mode, size and opacity. */
#ifndef ZEL_MENU_H
#define ZEL_MENU_H
#include <stddef.h>

enum { MK_ACTION = 0, MK_TOGGLE, MK_CHOICE, MK_SLIDER, MK_SUBMENU, MK_BACK, MK_INFO, MK_INFOLIST,
       MK_SPLIT };                      /* #160: a submenu row with a quick action in a square at its right end */

/* #160 MK_SPLIT: "Save state" / "Load state" on the main page.  Most of the row opens `page` (as
 * MK_SUBMENU); a square at the right end runs the action id / arg (the quick save / load) and shows
 * the host's value_text for it ("empty" or the time), dimmed when the host's enabled() says no.
 * Keys and pad: the row focused, Enter / A opens the page, Right moves the focus onto the square
 * (Menu.sub), where Enter / A runs the action and Left comes back; Up / Down leave the row (the
 * focus back on its main part).  When the square is disabled Right opens the page, as on any
 * submenu row.  Pointer: menu_hit says MH_QUICK over the square; menu_quick runs it.
 *
 * #163: the two squares look nothing alike (menu_sdl.c: save is a gold arrow down into a tray on
 * a warm square, load a teal circular restore arrow on a cool one), and a quick save that would
 * overwrite something is guarded by a confirm step.  The host's get() for a split row's id / arg
 * says whether its quick action destroys something (1: the quick slot holds a state the save would
 * overwrite); then the first confirm (a tap, a click, Enter / A on the square) only ARMS it
 * (MR_ARMED, menu_armed() true: the row says "Tap again to overwrite") and the second runs it.
 * Anything else disarms it: another key, the focus or the page moving, the menu closing, or the
 * front end's timer (menu_disarm, about 2 s).  Quick load has no guard: it destroys nothing on
 * disk, it is the one-press panic button the touch QLOAD pill and the F-key already are, and
 * now that its square is a different shape and colour it can no longer be hit for the save. */

enum {
    MP_MAIN = 0, MP_SAVE, MP_LOAD, MP_DISPLAY, MP_AUDIO, MP_GAME, MP_CONTROLS, MP_QUIT,
    MP_FIXES,                           /* #144: opt-in fixes of the original's own bugs (gameplay, off by default) */
    MP_LEGEND,                          /* #149: the legend / compendium (legend.h): its six pages and the spoiler option */
    MP_LEG_ITEMS, MP_LEG_ARMS, MP_LEG_SPELLS, MP_LEG_TOWNS, MP_LEG_BOSSES, MP_LEG_ENEMIES,
    MP_COUNT
};

enum {                                  /* what a row is bound to (the host's switch) */
    MI_NONE = 0,
    MI_RESUME, MI_SAVE_SLOT, MI_LOAD_SLOT, MI_MAP, MI_QUIT,           /* actions; arg = slot (-1 quick) */
    MI_FILTER, MI_VIDEO, MI_ASPECT, MI_ZOOM, MI_WIDE, MI_SMOOTH, MI_FULLSCREEN,
    MI_MUSIC, MI_SFX, MI_AUDIO_DEV,
    MI_SPEED,
    MI_TOUCH_MODE, MI_TOUCH_SIZE, MI_TOUCH_OPACITY,
    MI_TOUCH_HEIGHT,                    /* #157: the stick and buttons' height, Lowest .. Highest */
    MI_TOUCH_PILLS,                     /* #160: the pill row at the top of the controls or the bottom */
    MI_TOUCH_HAPTICS, MI_ORIENTATION,   /* mobile (#139 step 2): vibrate on press; portrait / landscape */
    MI_SPLIT,                           /* #143: split step (a step in two pictures): off / sprites (#143) / wipe (#161) */
    MI_FIX_FEATHER,                     /* #150: the Kioku Feather goes to the last sage */
    MI_FAST_TALK,                       /* #148: fast shops and talk (text typed 3x as fast #155, waits faster) */
    MI_MODERN_UI,                       /* #152: Modern UI (no keyboard needed in play; the speed's - / +, #145) */
    MI_MODERN_CTL,                      /* #154: Modern controls (JUMP its own button, Up only doors / ladders, Xbox-style layout) */
    MI_SPEED_STRIP,                     /* #154: the touch - SPEED n + strip back on screen (Modern UI; hidden by default) */
    MI_RESTORE,                         /* #154: the original's F7 Restore Game, without a keyboard (an action that closes the menu) */
    MI_KEYS,                            /* MK_INFOLIST: the key reference (host rows) */
    MI_TEXT,                            /* MK_INFO: a fixed line of text */
    MI_LEG_HIDE,                        /* #149: the legend hides what has not been reached (on by default) */
    MI_LEG_ITEMS, MI_LEG_ARMS, MI_LEG_SPELLS, MI_LEG_TOWNS, MI_LEG_BOSSES, MI_LEG_ENEMIES,   /* MK_INFOLIST: legend.h LG_* in order */
    MI_SMOOTH_LOCK,                     /* #161: "Lock step to display" (each step a whole number of refreshes) */
    MI_COUNT
};

#define MENU_SHOW_DESKTOP 1u            /* item mask bits; 0 = every layout */
#define MENU_SHOW_MOBILE  2u
#define MENU_SHOW_MODERN  4u            /* Modern UI is on (#152): a row with only this bit shows in either layout then */

typedef struct MenuItem {
    int         kind, id, arg;
    const char *label;
    int         page;                   /* MK_SUBMENU: the page it opens */
    int         lo, hi, step;           /* MK_CHOICE: values lo..hi (the host may narrow hi); MK_SLIDER: range and step */
    unsigned    show;                   /* MENU_SHOW_* mask, 0 = all */
    const char *hint;                   /* desktop: the hotkey that does the same ("F3"), or NULL */
    const char *value;                  /* MK_INFO: the right-hand text */
} MenuItem;

/* The front end's side.  get/set read and write a row's value (a toggle 0/1, a
 * choice index, a slider value; a split row's: its quick action overwrites something, #163);
 * act runs an action and returns MENU_ACT_CLOSE when the menu should close and forget its
 * place (save, load, quit), MENU_ACT_KEEP to close remembering it (the map), MENU_ACT_STAY
 * to stay open.  The rest are optional. */
typedef struct MenuHost {
    void *ctx;
    int  (*get)(void *ctx, int id, int arg);
    void (*set)(void *ctx, int id, int arg, int v);
    int  (*act)(void *ctx, int id, int arg);
    int  (*count)(void *ctx, int id);                                   /* a choice's number of values now (0: the item's) */
    void (*value_text)(void *ctx, int id, int arg, int v, char *out, size_t n);   /* "" = the model's default */
    int  (*enabled)(void *ctx, int id, int arg);                        /* 0: shown dimmed, skipped */
    int  (*info)(void *ctx, int id, int i, char *label, size_t ln, char *value, size_t vn);   /* MK_INFOLIST row i; 0 = no more, else MENU_INFO_* */
} MenuHost;

/* What an MK_INFOLIST row is (the info callback's return value, kept in MenuRow.v): a
 * label / value pair, an entry's heading (Left / Right jump between them: the legend, #149),
 * or a line of running text that takes the whole width. */
enum { MENU_INFO_ROW = 1, MENU_INFO_HEAD = 2, MENU_INFO_TEXT = 3 };

#define MENU_DEPTH    4
#define MENU_MAX_ROWS 640              /* the legend's pages are long (#149) */
#define MENU_TEXT     48

typedef struct MenuRow {
    const MenuItem *it;
    char label[MENU_TEXT];
    char value[MENU_TEXT];              /* the value as shown ("Sharp-bilinear", "On", "70%", "empty") */
    int  v;                             /* a toggle / choice / slider: the value itself */
    int  enabled;
    int  focusable;
    int  quick;                         /* MK_SPLIT: the square's action is enabled (host) */
} MenuRow;

typedef struct Menu {
    int      open;
    unsigned show;                      /* MENU_SHOW_DESKTOP or MENU_SHOW_MOBILE */
    int      depth;                     /* the page stack: page[0] is MP_MAIN */
    int      page[MENU_DEPTH], cur[MENU_DEPTH], top[MENU_DEPTH];
    MenuRow  row[MENU_MAX_ROWS];        /* the current page's visible rows (menu_refresh) */
    int      nrows;
    int      sub;                       /* #160: 1 = the focus is on the cursor row's quick square (MK_SPLIT) */
    int      armed;                     /* #163: the cursor row's square is armed: the next confirm runs it */
    int      parked;                    /* #163: closed remembering its place (page stack, rows, scroll) */
} Menu;

/* #163: Back (MN_BACK: the round ◂ in the title bar, Left / B on a submenu, Backspace, the right
 * mouse button) goes up one page and closes the menu from the main page.  Close (MN_CLOSE: Esc,
 * Android Back, the pad's Back / View, a tap or click outside the panel) closes it from any page
 * and REMEMBERS the page stack, the focused row (its square too) and the scroll: the next
 * menu_open reopens right there.  Two exceptions: on the Quit confirm close means "No, keep
 * playing" (the place is forgotten: a reopen never lands on "Quit the game?"), and an action that
 * leaves the menu forgets it too (Resume, a save, a load, Restore game: the act() result
 * MENU_ACT_CLOSE), except the map, which keeps it (MENU_ACT_KEEP). */
enum { MN_UP = 1, MN_DOWN, MN_LEFT, MN_RIGHT, MN_OK, MN_BACK, MN_HOME, MN_END, MN_CLOSE };
enum { MR_NONE = 0, MR_MOVED, MR_CHANGED, MR_PAGE, MR_CLOSE, MR_ARMED };
enum { MENU_ACT_STAY = 0, MENU_ACT_CLOSE = 1, MENU_ACT_KEEP = 2 };   /* act()'s result */

void menu_init(Menu *m, unsigned show);
/* Open on the main page with the cursor on Resume (so the old Esc-then-Enter
 * habit still resumes), or, when it was parked (#163), where it was closed. */
void menu_open(Menu *m, const MenuHost *h);
/* Close and forget the place (the next open is on Resume). */
void menu_close(Menu *m);
/* #163: close and remember the place (MN_CLOSE's; the front end's Start / pause key, the L key). */
void menu_park(Menu *m);
/* #163: is the cursor row's square armed (the next confirm overwrites)?  menu_disarm: the timer. */
int  menu_armed(const Menu *m);
void menu_disarm(Menu *m);
/* Open straight on `page`, one level under the main page (the legend's L key, #149); forgets a parked place. */
void menu_open_page(Menu *m, const MenuHost *h, int page);
/* Rebuild the current page's rows from the host (values, enabled state). */
void menu_refresh(Menu *m, const MenuHost *h);
/* One navigation step; returns MR_*.  MR_CLOSE means the menu closed itself
 * (Resume, Back on the main page, or an action whose act() asked for it). */
int  menu_nav(Menu *m, const MenuHost *h, int nav);
/* Pointer use: put the cursor on row i (hover), activate it (a click / tap),
 * step its value by dir (the arrow buttons), or set it (a slider drag). */
int  menu_focus(Menu *m, int i);
int  menu_activate(Menu *m, const MenuHost *h, int i);
int  menu_step(Menu *m, const MenuHost *h, int i, int dir);
int  menu_set_value(Menu *m, const MenuHost *h, int i, int v);
/* #160: run a split row's quick action (a tap on its square); MR_NONE when it is disabled,
 * MR_ARMED when it only armed (#163: the first press of a quick save that overwrites).
 * menu_focus_sub puts the cursor on row i and on its square (sub 1) or its main part (0). */
int  menu_quick(Menu *m, const MenuHost *h, int i);
int  menu_focus_sub(Menu *m, int i, int sub);

int         menu_page(const Menu *m);
int         menu_cursor(const Menu *m);
const char *menu_page_title(int page);
const MenuItem *menu_items(int page, int *n);            /* the static table (tests) */

/* ---------------------------------------------------------------- layout */
enum { MENU_LAYOUT_DESKTOP = 0, MENU_LAYOUT_MOBILE = 1 };
enum { MH_NONE = 0, MH_ROW, MH_LEFT, MH_RIGHT, MH_TRACK, MH_TITLE_BACK, MH_QUICK,   /* MH_QUICK: a split row's square (#160) */
       MH_OUTSIDE };                    /* #163: outside the panel (a tap there closes the menu, remembering) */

typedef struct MenuLayout {
    int mobile;
    int win_w, win_h;
    int px, py, pw, ph;                 /* the panel */
    int scale, title_scale;             /* font scales (integers: crisp) */
    int title_h, footer_h;
    int row_x, row_w, row_h, row_gap;
    int list_y, list_h;
    int nvis;                           /* rows that fit */
    int top;                            /* the first row shown */
    int arrow_w;                        /* the ◂ / ▸ buttons of a choice or slider row */
    int value_w;                        /* the value column (arrows included) */
    int quick_w, quick_gap;             /* #160: a split row's square (quick_w x row_h) and the gap before it */
    int back_x, back_y, back_r;         /* mobile: the round back button in the title bar */
} MenuLayout;

/* Lay the current page out for a w x h window.  Scrolls m->top so the cursor
 * is visible (unless `keep_top`, a finger drag owns the scroll). */
void menu_layout(MenuLayout *L, Menu *m, int w, int h, int layout, int keep_top);
/* Row i's rectangle (window pixels); 0 when it is scrolled out of view. */
int  menu_row_rect(const MenuLayout *L, int i, int *x, int *y, int *w, int *h);
/* #160: a split row's square (window pixels); 0 when it is scrolled out of view. */
int  menu_quick_rect(const MenuLayout *L, int i, int *x, int *y, int *w, int *h);
/* What is under (x, y): the row (or -1) and the part (MH_*). */
int  menu_hit(const MenuLayout *L, const Menu *m, int x, int y, int *part);
/* A slider row's track (window pixels) and the value under x. */
void menu_track(const MenuLayout *L, int i, int *x0, int *x1, int *y);
int  menu_track_value(const MenuLayout *L, const MenuItem *it, int i, int x);
/* Scroll by `rows` (a drag or the wheel), clamped. */
void menu_scroll(Menu *m, const MenuLayout *L, int rows);

int  menu_layout_by_name(const char *s);              /* "desktop" / "mobile"; -1 unknown */

#endif
