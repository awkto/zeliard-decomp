/* menu_sdl.h -- the in-game menu's SDL half (issue #139 step 1): drawing and input.
 *
 * menu.c owns the tree, the navigation and the layout; this draws a page over
 * whatever is already rendered (the paused game picture, after the display
 * filter, like touch_draw) at the window's own resolution, and turns keyboard,
 * controller, mouse and finger events into menu.c calls.  Two looks:
 *   - mobile (Android, or --menu-layout mobile): touch first, big pill rows in
 *     the navy / gold / teal palette of the shipped Zeliard apps, a round back
 *     button, switches, arrow buttons and draggable sliders; portrait and
 *     landscape;
 *   - desktop: a compact centred panel, keyboard hints next to each row, mouse
 *     hover / click / wheel.
 * Not built into the web page (it keeps its HTML settings panel): main.c only
 * uses this when ZEL_MENU is defined. */
#ifndef ZEL_MENU_SDL_H
#define ZEL_MENU_SDL_H
#include "menu.h"
#if defined(HAVE_SDL) && !defined(__EMSCRIPTEN__)
#include <SDL.h>

typedef struct MenuUI {
    Menu        m;
    MenuLayout  L;
    int         layout;                 /* MENU_LAYOUT_* */
    SDL_Texture *font;                  /* the glyph atlas, made on first draw */
    SDL_Renderer *font_ren;
    int         out_w, out_h;           /* the output size the layout was made for */
    /* one finger (or the mouse button) at a time */
    long long   fid;
    int         fdown, fx0, fy0, frow, fpart, fdrag, fscrolled, fscroll_px;
    int         mdrag;                  /* the mouse is dragging row frow's slider */
    int         keep_top;               /* a drag or the wheel set the scroll; the cursor need not be shown */
    int         mout;                   /* #163: the mouse button went down outside the panel */
    int         arm_src;                /* #163: the input that armed the quick save (MENU_SRC_*): the row names it */
    Uint32      arm_t;                  /* #163: when the quick save square was armed (SDL_GetTicks) */
} MenuUI;

enum { MENU_SRC_KEY = 0, MENU_SRC_PAD, MENU_SRC_MOUSE, MENU_SRC_TOUCH };
#define MENU_ARM_MS 2000                /* #163: an armed quick save disarms itself after this long */

void menu_ui_init(MenuUI *u, int layout);
int  menu_ui_open(const MenuUI *u);
void menu_ui_show(MenuUI *u, const MenuHost *h);       /* open on Resume, or where it was closed (#163) */
void menu_ui_show_page(MenuUI *u, const MenuHost *h, int page);   /* open on `page` (the legend's L key), fresh */
void menu_ui_hide(MenuUI *u);                          /* close remembering the place (#163: menu_park) */

/* Feed one SDL event while the menu is open; returns MR_* (MR_CLOSE: it
 * closed, resume), or -1 when the event is not the menu's (the caller may
 * still use it: a hotkey, say). */
int  menu_ui_event(MenuUI *u, const MenuHost *h, const SDL_Event *e, SDL_Window *win, SDL_Renderer *ren);
/* Draw the open menu over the current target. */
void menu_ui_draw(MenuUI *u, const MenuHost *h, SDL_Renderer *ren);
void menu_ui_shutdown(MenuUI *u);
#endif
#endif
