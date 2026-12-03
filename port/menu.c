/* menu.c -- the in-game menu's model and layout (issue #139 step 1); see menu.h.
 * Pure C: no SDL, no engine.  The drawing and the event plumbing are menu_sdl.c. */
#include "menu.h"
#include "menufont.h"
#include <stdio.h>
#include <string.h>

#define N(a) (int)(sizeof (a) / sizeof (a)[0])
#define D MENU_SHOW_DESKTOP
#define M MENU_SHOW_MOBILE
#define U MENU_SHOW_MODERN

/* -------------------------------------------------------------- the tree */
static const MenuItem p_main[] = {
    { MK_ACTION,  MI_RESUME,    0, "Resume",        0,           0, 0, 0, 0, "Esc", NULL },
    { MK_SLIDER,  MI_SPEED,     0, "Speed",         0,           0, 9, 1, U, "F9", NULL },   /* Modern UI (#145): one step from the game, left / right live */
    /* #160: one row each, the page on most of it and the quick save / load (#154's rows, the touch SAVE / LOAD
     * pills before that) in a square at its right end; every layout */
    { MK_SPLIT,   MI_SAVE_SLOT, -1, "Save state",   MP_SAVE,     0, 0, 0, 0, "Ctrl+1-9", NULL },
    { MK_SPLIT,   MI_LOAD_SLOT, -1, "Load state",   MP_LOAD,     0, 0, 0, 0, "Alt+1-9", NULL },
    { MK_ACTION,  MI_RESTORE,   0, "Restore game",  0,           0, 0, 0, 0, "F7", NULL },   /* #154: the original's F7, keyboard-free */
    { MK_SUBMENU, MI_NONE,      0, "Display",       MP_DISPLAY,  0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,      0, "Audio",         MP_AUDIO,    0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,      0, "Game",          MP_GAME,     0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,      0, "Fixes",         MP_FIXES,    0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,      0, "Controls",      MP_CONTROLS, 0, 0, 0, 0, NULL, NULL },
    { MK_ACTION,  MI_MAP,       0, "Map",           0,           0, 0, 0, 0, "M", NULL },
    { MK_SUBMENU, MI_NONE,      0, "Legend",        MP_LEGEND,   0, 0, 0, 0, "L", NULL },    /* #149 */
    { MK_SUBMENU, MI_NONE,      0, "Quit",          MP_QUIT,     0, 0, 0, 0, "Q", NULL },
};
static const MenuItem p_save[] = {
    { MK_ACTION, MI_SAVE_SLOT, -1, "Quick save", 0, 0, 0, 0, 0, "Ctrl+.", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  1, "Slot 1", 0, 0, 0, 0, 0, "Ctrl+1", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  2, "Slot 2", 0, 0, 0, 0, 0, "Ctrl+2", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  3, "Slot 3", 0, 0, 0, 0, 0, "Ctrl+3", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  4, "Slot 4", 0, 0, 0, 0, 0, "Ctrl+4", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  5, "Slot 5", 0, 0, 0, 0, 0, "Ctrl+5", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  6, "Slot 6", 0, 0, 0, 0, 0, "Ctrl+6", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  7, "Slot 7", 0, 0, 0, 0, 0, "Ctrl+7", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  8, "Slot 8", 0, 0, 0, 0, 0, "Ctrl+8", NULL },
    { MK_ACTION, MI_SAVE_SLOT,  9, "Slot 9", 0, 0, 0, 0, 0, "Ctrl+9", NULL },
    { MK_BACK,   MI_NONE,       0, "Back",   0, 0, 0, 0, 0, "Bksp", NULL },
};
static const MenuItem p_load[] = {
    { MK_ACTION, MI_LOAD_SLOT, -1, "Quick load", 0, 0, 0, 0, 0, "Ctrl+\\", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  1, "Slot 1", 0, 0, 0, 0, 0, "Alt+1", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  2, "Slot 2", 0, 0, 0, 0, 0, "Alt+2", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  3, "Slot 3", 0, 0, 0, 0, 0, "Alt+3", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  4, "Slot 4", 0, 0, 0, 0, 0, "Alt+4", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  5, "Slot 5", 0, 0, 0, 0, 0, "Alt+5", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  6, "Slot 6", 0, 0, 0, 0, 0, "Alt+6", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  7, "Slot 7", 0, 0, 0, 0, 0, "Alt+7", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  8, "Slot 8", 0, 0, 0, 0, 0, "Alt+8", NULL },
    { MK_ACTION, MI_LOAD_SLOT,  9, "Slot 9", 0, 0, 0, 0, 0, "Alt+9", NULL },
    { MK_BACK,   MI_NONE,       0, "Back",   0, 0, 0, 0, 0, "Bksp", NULL },
};
static const MenuItem p_display[] = {
    { MK_CHOICE, MI_FILTER,     0, "Filter",           0, 0, 6, 1, 0, "F3", NULL },
    { MK_CHOICE, MI_ZOOM,       0, "Zoom",             0, 0, 3, 1, 0, "Z", NULL },
    { MK_TOGGLE, MI_WIDE,       0, "Widescreen",       0, 0, 1, 1, 0, "W", NULL },
    { MK_CHOICE, MI_SMOOTH,     0, "Smooth scrolling", 0, 0, 4, 1, 0, "T", NULL },
    { MK_TOGGLE, MI_SMOOTH_LOCK, 0, "Lock step to display", 0, 0, 1, 1, 0, NULL, NULL },   /* #161 */
    { MK_CHOICE, MI_SPLIT,      0, "Split step",       0, 0, 2, 1, 0, NULL, NULL },         /* #161: off / sprites / wipe */
    { MK_CHOICE, MI_ASPECT,     0, "Aspect",           0, 0, 1, 1, 0, NULL, NULL },
    { MK_TOGGLE, MI_FULLSCREEN, 0, "Fullscreen",       0, 0, 1, 1, D, "F11", NULL },
    { MK_CHOICE, MI_ORIENTATION, 0, "Orientation",     0, 0, 1, 1, M, NULL, NULL },
    { MK_CHOICE, MI_VIDEO,      0, "Video driver",     0, 0, 5, 1, 0, NULL, NULL },
    { MK_BACK,   MI_NONE,       0, "Back",             0, 0, 0, 0, 0, "Bksp", NULL },
};
static const MenuItem p_audio[] = {
    { MK_TOGGLE, MI_MUSIC,     0, "Music",         0, 0, 1, 1, 0, "F1", NULL },
    { MK_TOGGLE, MI_SFX,       0, "Sound effects", 0, 0, 1, 1, 0, "F2", NULL },
    { MK_CHOICE, MI_AUDIO_DEV, 0, "Sound device",  0, 0, 2, 1, 0, NULL, NULL },
    { MK_BACK,   MI_NONE,      0, "Back",          0, 0, 0, 0, 0, "Bksp", NULL },
};
static const MenuItem p_game[] = {
    { MK_SLIDER, MI_SPEED, 0, "Speed",         0, 0, 9, 1, 0, "F9", NULL },
    { MK_TOGGLE, MI_MODERN_UI, 0, "Modern UI", 0, 0, 1, 1, 0, NULL, NULL },   /* #152: nothing in play needs a keyboard */
    { MK_TOGGLE, MI_MODERN_CTL, 0, "Modern controls", 0, 0, 1, 1, 0, NULL, NULL },   /* #154: JUMP button, Up only doors / ladders */
    { MK_INFO,   MI_TEXT,  0, "Combo attack",  0, 0, 0, 0, D, NULL, "hold A" },
    { MK_INFO,   MI_TEXT,  0, "Auto-fire",     0, 0, 0, 0, D, NULL, "hold S" },
    { MK_INFO,   MI_TEXT,  0, "Held thrust",   0, 0, 0, 0, D, NULL, "Down + S" },
    { MK_INFO,   MI_TEXT,  0, "Fast-forward",  0, 0, 0, 0, D, NULL, "hold Shift" },
    { MK_INFO,   MI_TEXT,  0, "Combo attack",  0, 0, 0, 0, M, NULL, "gold button" },
    { MK_INFO,   MI_TEXT,  0, "Auto-fire",     0, 0, 0, 0, M, NULL, "hold SWORD" },
    { MK_INFO,   MI_TEXT,  0, "Fast-forward",  0, 0, 0, 0, M, NULL, "hold FF" },
    { MK_BACK,   MI_NONE,  0, "Back",          0, 0, 0, 0, 0, "Bksp", NULL },
};
/* #144: the original's own bugs, each fixed only when asked for, and opt-in changes to its pacing (off = the original) */
static const MenuItem p_fixes[] = {
    { MK_TOGGLE, MI_FIX_FEATHER, 0, "Feather to last sage", 0, 0, 1, 1, 0, NULL, NULL },
    { MK_TOGGLE, MI_FAST_TALK,   0, "Fast shops & talk",    0, 0, 1, 1, 0, NULL, NULL },
    { MK_BACK,   MI_NONE,        0, "Back",                 0, 0, 0, 0, 0, "Bksp", NULL },
};
static const MenuItem p_controls[] = {
    { MK_CHOICE,   MI_TOUCH_MODE,    0, "Touch controls",     0, 0,  2,  1, M, NULL, NULL },
    { MK_SLIDER,   MI_TOUCH_SIZE,    0, "Size",               0, 50, 200, 10, M, NULL, NULL },
    { MK_SLIDER,   MI_TOUCH_HEIGHT,  0, "Height",             0, 0,  4,  1, M, NULL, NULL },   /* #157: Lowest .. Highest */
    { MK_CHOICE,   MI_TOUCH_PILLS,   0, "Buttons row",        0, 0,  1,  1, M, NULL, NULL },   /* #160: Top / Bottom */
    { MK_SLIDER,   MI_TOUCH_OPACITY, 0, "Opacity",            0, 10, 100, 10, M, NULL, NULL },
    { MK_TOGGLE,   MI_TOUCH_HAPTICS, 0, "Vibrate on press",   0, 0,  1,  1, M, NULL, NULL },
    { MK_TOGGLE,   MI_SPEED_STRIP,   0, "Speed buttons",      0, 0,  1,  1, M, NULL, NULL },   /* #154: the - SPEED + strip (Modern UI) */
    { MK_INFOLIST, MI_KEYS,          0, "",                   0, 0,  0,  0, D, NULL, NULL },
    { MK_BACK,     MI_NONE,          0, "Back",               0, 0,  0,  0, 0, "Bksp", NULL },
};
/* #149: the legend.  Each page is one MK_INFOLIST the host fills from legend.c. */
static const MenuItem p_legend[] = {
    { MK_SUBMENU, MI_NONE,     0, "Items",             MP_LEG_ITEMS,   0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,     0, "Weapons & shields", MP_LEG_ARMS,    0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,     0, "Spells",            MP_LEG_SPELLS,  0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,     0, "Towns",             MP_LEG_TOWNS,   0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,     0, "Bosses",            MP_LEG_BOSSES,  0, 0, 0, 0, NULL, NULL },
    { MK_SUBMENU, MI_NONE,     0, "Enemies",           MP_LEG_ENEMIES, 0, 0, 0, 0, NULL, NULL },
    { MK_TOGGLE,  MI_LEG_HIDE, 0, "Hide unreached",    0,              0, 1, 1, 0, NULL, NULL },
    { MK_BACK,    MI_NONE,     0, "Back",              0,              0, 0, 0, 0, "Bksp", NULL },
};
#define LEG_PAGE(name, id) static const MenuItem name[] = { \
    { MK_INFOLIST, id,      0, "",     0, 0, 0, 0, 0, NULL, NULL }, \
    { MK_BACK,     MI_NONE, 0, "Back", 0, 0, 0, 0, 0, "Bksp", NULL }, }
LEG_PAGE(p_leg_items, MI_LEG_ITEMS);   LEG_PAGE(p_leg_arms, MI_LEG_ARMS);     LEG_PAGE(p_leg_spells, MI_LEG_SPELLS);
LEG_PAGE(p_leg_towns, MI_LEG_TOWNS);   LEG_PAGE(p_leg_bosses, MI_LEG_BOSSES); LEG_PAGE(p_leg_enemies, MI_LEG_ENEMIES);

static const MenuItem p_quit[] = {
    { MK_ACTION, MI_RESUME, 0, "No, keep playing", 0, 0, 0, 0, 0, "Esc", NULL },   /* #163: resumes (it used to go up) */
    { MK_ACTION, MI_QUIT, 0, "Yes, quit",        0, 0, 0, 0, 0, "Q", NULL },
};

static const struct { const MenuItem *it; int n; const char *title; } pages[MP_COUNT] = {
    [MP_MAIN]     = { p_main,     N(p_main),     "Paused" },
    [MP_SAVE]     = { p_save,     N(p_save),     "Save state" },
    [MP_LOAD]     = { p_load,     N(p_load),     "Load state" },
    [MP_DISPLAY]  = { p_display,  N(p_display),  "Display" },
    [MP_AUDIO]    = { p_audio,    N(p_audio),    "Audio" },
    [MP_GAME]     = { p_game,     N(p_game),     "Game" },
    [MP_CONTROLS] = { p_controls, N(p_controls), "Controls" },
    [MP_QUIT]     = { p_quit,     N(p_quit),     "Quit the game?" },
    [MP_FIXES]    = { p_fixes,    N(p_fixes),    "Fixes" },
    [MP_LEGEND]   = { p_legend,   N(p_legend),   "Legend" },
    [MP_LEG_ITEMS]   = { p_leg_items,   N(p_leg_items),   "Items" },
    [MP_LEG_ARMS]    = { p_leg_arms,    N(p_leg_arms),    "Weapons & shields" },
    [MP_LEG_SPELLS]  = { p_leg_spells,  N(p_leg_spells),  "Spells" },
    [MP_LEG_TOWNS]   = { p_leg_towns,   N(p_leg_towns),   "Towns" },
    [MP_LEG_BOSSES]  = { p_leg_bosses,  N(p_leg_bosses),  "Bosses" },
    [MP_LEG_ENEMIES] = { p_leg_enemies, N(p_leg_enemies), "Enemies" },
};

const MenuItem *menu_items(int page, int *n)
{
    if (page < 0 || page >= MP_COUNT) { *n = 0; return NULL; }
    *n = pages[page].n;
    return pages[page].it;
}
const char *menu_page_title(int page) { return page >= 0 && page < MP_COUNT ? pages[page].title : ""; }
int menu_page(const Menu *m) { return m->page[m->depth]; }
int menu_cursor(const Menu *m) { return m->cur[m->depth]; }

int menu_layout_by_name(const char *s)
{
    if (!s) return -1;
    if (!strcmp(s, "desktop")) return MENU_LAYOUT_DESKTOP;
    if (!strcmp(s, "mobile")) return MENU_LAYOUT_MOBILE;
    return -1;
}

/* ---------------------------------------------------------------- values */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int choice_hi(const MenuItem *it, const MenuHost *h)
{
    int n = h && h->count ? h->count(h->ctx, it->id) : 0;
    return n > 0 ? it->lo + n - 1 : it->hi;
}
static int get(const MenuHost *h, const MenuItem *it) { return h && h->get ? h->get(h->ctx, it->id, it->arg) : 0; }
static void set(const MenuHost *h, const MenuItem *it, int v) { if (h && h->set) h->set(h->ctx, it->id, it->arg, v); }

static void value_text(const MenuHost *h, const MenuItem *it, char *out, size_t n)
{
    out[0] = 0;
    switch (it->kind) {
    case MK_TOGGLE: case MK_CHOICE: case MK_SLIDER: {
        int v = get(h, it);
        if (h && h->value_text) h->value_text(h->ctx, it->id, it->arg, v, out, n);
        if (!out[0]) {
            if (it->kind == MK_TOGGLE) snprintf(out, n, "%s", v ? "On" : "Off");
            else snprintf(out, n, "%d", v);
        }
        break;
    }
    case MK_ACTION: case MK_SPLIT:
        if (h && h->value_text) h->value_text(h->ctx, it->id, it->arg, 0, out, n);   /* a slot's "empty" / time */
        break;
    case MK_INFO:
        if (it->value) snprintf(out, n, "%s", it->value);
        break;
    default: break;
    }
}

static int focusable(const MenuRow *r) { return r->enabled && r->focusable; }

void menu_refresh(Menu *m, const MenuHost *h)
{
    int n, page = menu_page(m);
    const MenuItem *it = menu_items(page, &n);
    m->nrows = 0;
    for (int i = 0; i < n && m->nrows < MENU_MAX_ROWS; i++) {
        if (it[i].show && !(it[i].show & m->show)) continue;
        if (it[i].kind == MK_INFOLIST) {
            for (int k = 0; h && h->info && m->nrows < MENU_MAX_ROWS; k++) {
                MenuRow *r = &m->row[m->nrows];
                memset(r, 0, sizeof *r);
                int kind = h->info(h->ctx, it[i].id, k, r->label, sizeof r->label, r->value, sizeof r->value);
                if (!kind) break;
                r->it = &it[i]; r->enabled = 1; r->focusable = 1; r->v = kind;   /* MENU_INFO_* */
                m->nrows++;
            }
            continue;
        }
        MenuRow *r = &m->row[m->nrows++];
        memset(r, 0, sizeof *r);
        r->it = &it[i];
        snprintf(r->label, sizeof r->label, "%s", it[i].label);
        if (it[i].kind == MK_TOGGLE || it[i].kind == MK_CHOICE || it[i].kind == MK_SLIDER || it[i].kind == MK_SPLIT) r->v = get(h, &it[i]);   /* #163: a split row's: its quick action overwrites */
        value_text(h, &it[i], r->value, sizeof r->value);
        r->enabled = !(h && h->enabled) || it[i].kind == MK_BACK || it[i].kind == MK_SUBMENU || it[i].kind == MK_SPLIT ||
                     h->enabled(h->ctx, it[i].id, it[i].arg);
        if (it[i].kind == MK_SPLIT) r->quick = !(h && h->enabled) || h->enabled(h->ctx, it[i].id, it[i].arg);   /* the square */
        r->focusable = 1;
    }
    int *c = &m->cur[m->depth];
    if (*c >= m->nrows) *c = m->nrows - 1;
    if (*c < 0) *c = 0;
    if (m->nrows && !focusable(&m->row[*c])) {           /* the cursor's row was disabled: the next one that is not */
        for (int i = 1; i < m->nrows; i++) {
            int j = (*c + i) % m->nrows;
            if (focusable(&m->row[j])) { *c = j; break; }
        }
    }
    if (*c >= m->nrows || m->row[*c].it->kind != MK_SPLIT || !m->row[*c].quick) m->sub = 0;   /* #160: the square went dim */
    if (!m->sub || !m->row[*c].v) m->armed = 0;                    /* #163: ...or has nothing left to overwrite */
}

/* #160: is the focus on the cursor row's quick square? */
static int on_quick(const Menu *m)
{
    int c = m->cur[m->depth];
    return m->sub && c >= 0 && c < m->nrows && m->row[c].it->kind == MK_SPLIT && m->row[c].quick;
}

/* the row a page opens on: the first one that does something (not a line of text) */
static int first_row(const Menu *m)
{
    for (int i = 0; i < m->nrows; i++)
        if (focusable(&m->row[i]) && m->row[i].it->kind != MK_INFO && m->row[i].it->kind != MK_INFOLIST)
            return m->row[i].it->kind == MK_BACK && i > 0 ? 0 : i;     /* a page of text and Back (the key list) opens at its top */
    for (int i = 0; i < m->nrows; i++) if (focusable(&m->row[i])) return i;
    return 0;
}

void menu_init(Menu *m, unsigned show)
{
    memset(m, 0, sizeof *m);
    m->show = show ? show : MENU_SHOW_DESKTOP;
}

static void enter_page(Menu *m, const MenuHost *h, int page)
{
    m->page[m->depth] = page;
    m->cur[m->depth] = 0;
    m->top[m->depth] = 0;
    m->sub = 0;
    m->armed = 0;
    menu_refresh(m, h);
    m->cur[m->depth] = first_row(m);
}

void menu_open(Menu *m, const MenuHost *h)
{
    m->open = 1;
    m->armed = 0;
    if (m->parked && m->depth >= 0 && m->depth < MENU_DEPTH) {   /* #163: where it was closed */
        m->parked = 0;
        menu_refresh(m, h);                         /* the rows may have changed meanwhile: the cursor is clamped */
        return;
    }
    m->parked = 0;
    m->depth = 0;
    enter_page(m, h, MP_MAIN);
}

void menu_close(Menu *m) { m->open = 0; m->depth = 0; m->sub = 0; m->armed = 0; m->parked = 0; }
void menu_park(Menu *m) { if (m->open) m->parked = 1; m->open = 0; m->armed = 0; }

int  menu_armed(const Menu *m) { return m->open && m->armed && on_quick(m); }
void menu_disarm(Menu *m) { m->armed = 0; }

void menu_open_page(Menu *m, const MenuHost *h, int page)
{
    m->parked = 0;
    menu_open(m, h);
    if (page <= MP_MAIN || page >= MP_COUNT) return;
    m->depth = 1;
    enter_page(m, h, page);
}

static int back(Menu *m, const MenuHost *h)
{
    if (m->depth == 0) { menu_park(m); return MR_CLOSE; }     /* #163: Back on the main page closes it, remembering the row */
    m->depth--;
    m->sub = 0;
    m->armed = 0;
    menu_refresh(m, h);
    return MR_PAGE;
}

static int change(Menu *m, const MenuHost *h, int i, int dir)
{
    const MenuRow *r = &m->row[i];
    const MenuItem *it = r->it;
    if (!r->enabled) return MR_NONE;
    int v = get(h, it), nv = v;
    switch (it->kind) {
    case MK_TOGGLE: nv = !v; break;
    case MK_CHOICE: {
        int lo = it->lo, hi = choice_hi(it, h), span = hi - lo + 1;
        if (span <= 1) return MR_NONE;
        nv = lo + (((v - lo + dir) % span) + span) % span;          /* wraps, like the hotkeys */
        break;
    }
    case MK_SLIDER: nv = clampi(v + dir * (it->step ? it->step : 1), it->lo, it->hi); break;
    default: return MR_NONE;
    }
    if (nv == v) return MR_NONE;
    set(h, it, nv);
    menu_refresh(m, h);
    return MR_CHANGED;
}

/* #163: an action's result: close forgetting the place, close keeping it (the map), or stay */
static int acted(Menu *m, const MenuHost *h, int r)
{
    if (r == MENU_ACT_KEEP) { menu_park(m); return MR_CLOSE; }
    if (r) { menu_close(m); return MR_CLOSE; }
    menu_refresh(m, h);
    return MR_CHANGED;
}

static int ok(Menu *m, const MenuHost *h, int i)
{
    const MenuRow *r = &m->row[i];
    const MenuItem *it = r->it;
    if (!r->enabled) return MR_NONE;
    switch (it->kind) {
    case MK_ACTION:
        if (it->id == MI_RESUME) { menu_close(m); return MR_CLOSE; }
        return acted(m, h, h && h->act ? h->act(h->ctx, it->id, it->arg) : MENU_ACT_STAY);
    case MK_SPLIT:                                                /* #160: the row's main part opens its page */
    case MK_SUBMENU:
        if (m->depth + 1 >= MENU_DEPTH) return MR_NONE;
        m->depth++;
        enter_page(m, h, it->page);
        return MR_PAGE;
    case MK_BACK: return back(m, h);
    case MK_TOGGLE: case MK_CHOICE: return change(m, h, i, +1);
    default: return MR_NONE;                                      /* a slider or a line of text: Enter does nothing */
    }
}

/* #149: Left / Right on a list of headed entries (the legend) jump to the previous / next
 * heading and scroll it to the top.  Returns MR_NONE when there is none that way. */
static int jump_head(Menu *m, int dir)
{
    int c = m->cur[m->depth];
    for (int j = c + dir; j >= 0 && j < m->nrows; j += dir) {
        const MenuRow *r = &m->row[j];
        if (r->it->kind == MK_INFOLIST && r->v == MENU_INFO_HEAD && focusable(r)) {
            m->cur[m->depth] = j; m->top[m->depth] = j;
            return MR_MOVED;
        }
    }
    return MR_NONE;
}

/* #160: a split row's square: the host's action, closing the menu when it asks (as an MK_ACTION row).
 * #163: when it would overwrite something (the row's v) the first press only arms it. */
static int quick(Menu *m, const MenuHost *h, int i)
{
    const MenuRow *r = &m->row[i];
    if (r->it->kind != MK_SPLIT || !r->quick) return MR_NONE;
    if (r->v && !m->armed) { m->armed = 1; return MR_ARMED; }
    m->armed = 0;
    return acted(m, h, h && h->act ? h->act(h->ctx, r->it->id, r->it->arg) : MENU_ACT_STAY);
}

static int move(Menu *m, int dir)
{
    int c = m->cur[m->depth];
    m->sub = 0;                                               /* #160: a row is entered on its main part */
    m->armed = 0;
    for (int i = 1; i <= m->nrows; i++) {
        int j = c + dir * i;
        if (j < 0 || j >= m->nrows) return MR_NONE;           /* no wrap: the ends are a wall, scrolling stays readable */
        if (focusable(&m->row[j])) { m->cur[m->depth] = j; return MR_MOVED; }
    }
    return MR_NONE;
}

int menu_nav(Menu *m, const MenuHost *h, int nav)
{
    if (!m->open) return MR_NONE;
    if (!m->nrows) menu_refresh(m, h);
    int c = m->cur[m->depth];
    if (nav != MN_OK) m->armed = 0;                           /* #163: anything but the confirm disarms */
    switch (nav) {
    case MN_UP:   return move(m, -1);
    case MN_DOWN: return move(m, +1);
    case MN_HOME: m->cur[m->depth] = -1; if (move(m, +1) != MR_MOVED) m->cur[m->depth] = c; return MR_MOVED;
    case MN_END:  m->cur[m->depth] = m->nrows; if (move(m, -1) != MR_MOVED) m->cur[m->depth] = c; return MR_MOVED;
    case MN_LEFT: case MN_RIGHT: {
        if (c >= m->nrows) return MR_NONE;
        const MenuItem *it = m->row[c].it;
        if (it->kind == MK_SPLIT) {                       /* #160: Right onto the square, Left back off it */
            if (nav == MN_RIGHT) {
                if (on_quick(m)) return MR_NONE;
                if (m->row[c].quick) { m->sub = 1; return MR_MOVED; }
                return ok(m, h, c);                       /* no quick save to load: Right opens the page, as a submenu's */
            }
            if (on_quick(m)) { m->sub = 0; return MR_MOVED; }
        }
        if (it->kind == MK_TOGGLE || it->kind == MK_CHOICE || it->kind == MK_SLIDER) return change(m, h, c, nav == MN_LEFT ? -1 : +1);
        if (nav == MN_RIGHT && it->kind == MK_SUBMENU) return ok(m, h, c);
        if (it->kind == MK_INFOLIST) {                    /* a headed list: from heading to heading */
            int r = jump_head(m, nav == MN_LEFT ? -1 : +1);
            if (r != MR_NONE || nav == MN_RIGHT) return r;
        }
        if (nav == MN_LEFT && m->depth > 0) return back(m, h);
        return MR_NONE;
    }
    case MN_OK:   return c >= m->nrows ? MR_NONE : on_quick(m) ? quick(m, h, c) : ok(m, h, c);
    case MN_BACK: return back(m, h);
    case MN_CLOSE:                                            /* #163: close, remembering the place */
        if (menu_page(m) == MP_QUIT) menu_close(m);           /* ...but on the Quit confirm it is "No, keep playing" */
        else menu_park(m);
        return MR_CLOSE;
    default:      return MR_NONE;
    }
}

int menu_focus(Menu *m, int i) { return menu_focus_sub(m, i, 0); }
int menu_focus_sub(Menu *m, int i, int sub)
{
    if (i < 0 || i >= m->nrows || !focusable(&m->row[i])) return MR_NONE;
    sub = sub && m->row[i].it->kind == MK_SPLIT && m->row[i].quick;
    if (m->cur[m->depth] == i && m->sub == sub) return MR_NONE;
    m->cur[m->depth] = i;
    m->sub = sub;
    m->armed = 0;                                             /* #163: the focus left the armed square */
    return MR_MOVED;
}
int menu_activate(Menu *m, const MenuHost *h, int i)
{
    if (i < 0 || i >= m->nrows || !focusable(&m->row[i])) return MR_NONE;
    m->cur[m->depth] = i;
    m->sub = 0;
    m->armed = 0;
    return ok(m, h, i);
}
int menu_quick(Menu *m, const MenuHost *h, int i)
{
    if (i < 0 || i >= m->nrows || !focusable(&m->row[i]) || m->row[i].it->kind != MK_SPLIT || !m->row[i].quick) return MR_NONE;
    if (m->cur[m->depth] != i || !m->sub) m->armed = 0;      /* #163: armed is the focused square's */
    m->cur[m->depth] = i;
    m->sub = 1;
    return quick(m, h, i);
}
int menu_step(Menu *m, const MenuHost *h, int i, int dir)
{
    if (i < 0 || i >= m->nrows || !focusable(&m->row[i])) return MR_NONE;
    m->cur[m->depth] = i;
    m->sub = 0; m->armed = 0;
    return change(m, h, i, dir < 0 ? -1 : +1);
}
int menu_set_value(Menu *m, const MenuHost *h, int i, int v)
{
    if (i < 0 || i >= m->nrows || !m->row[i].enabled) return MR_NONE;
    const MenuItem *it = m->row[i].it;
    if (it->kind != MK_SLIDER) return MR_NONE;
    int st = it->step ? it->step : 1;
    v = clampi(it->lo + (v - it->lo + st / 2) / st * st, it->lo, it->hi);
    m->cur[m->depth] = i;
    m->sub = 0; m->armed = 0;
    if (v == get(h, it)) return MR_NONE;
    set(h, it, v);
    menu_refresh(m, h);
    return MR_CHANGED;
}

/* ---------------------------------------------------------------- layout */
void menu_layout(MenuLayout *L, Menu *m, int w, int h, int layout, int keep_top)
{
    memset(L, 0, sizeof *L);
    L->mobile = layout == MENU_LAYOUT_MOBILE;
    L->win_w = w; L->win_h = h;
    int n = m->nrows > 0 ? m->nrows : 1;
    if (L->mobile) {
        /* touch first: rows about a ninth of the short side (a thumb on a phone), the text a
         * third of a row, a column capped in width so landscape and tablets do not stretch it */
        int u = w < h ? w : h;
        int margin = u * 3 / 100;
        L->row_h = u * 11 / 100;
        if (L->row_h < 40) L->row_h = 40;
        L->row_gap = L->row_h / 7;
        L->scale = (L->row_h * 36 / 100) / MENUFONT_H;
        if (L->scale < 1) L->scale = 1;
        L->title_scale = L->scale + 1;
        L->title_h = L->row_h * 6 / 5;
        L->footer_h = margin;
        L->pw = w - 2 * margin;
        if (L->pw > u * 13 / 10) L->pw = u * 13 / 10;
        int pad = L->row_h / 5;
        L->row_w = L->pw - 2 * pad;
        L->arrow_w = L->row_h * 3 / 4;
        L->value_w = L->row_w * 54 / 100;
        L->quick_w = L->row_h;                          /* #160: a thumb-sized square */
        L->quick_gap = L->row_h / 6;
        int avail = h - 2 * margin;
        int want = L->title_h + n * (L->row_h + L->row_gap) + L->footer_h;
        L->ph = want < avail ? want : avail;
        L->px = (w - L->pw) / 2;
        L->py = (h - L->ph) / 2;
        if (h > w) L->py = h - margin - L->ph;          /* portrait: under the thumbs, the paused picture left in view at the top */
        L->row_x = L->px + pad;
        L->back_r = L->title_h * 30 / 100;
        L->back_x = L->px + pad + L->back_r;
        L->back_y = L->py + L->title_h / 2;
    } else {
        /* compact: the text at an integer scale of the window height, rows a line and a bit */
        int s = h / 380;
        if (s < 1) s = 1;
        if (s > 4) s = 4;
        L->scale = s;
        L->title_scale = s + 1;
        L->row_h = MENUFONT_H * s + 7 * s;
        L->row_gap = s;
        L->title_h = MENUFONT_H * (s + 1) + 12 * s;
        L->footer_h = MENUFONT_H * s + 10 * s;
        L->pw = 46 * 8 * s;
        if (L->pw > w - 8 * s) L->pw = w - 8 * s;
        int pad = 8 * s;
        L->row_w = L->pw - 2 * pad;
        L->arrow_w = 10 * s;
        L->value_w = L->row_w * 44 / 100;
        L->quick_w = L->row_h;                          /* #160: the square */
        L->quick_gap = 2 * s;
        int avail = h - 8 * s;
        int want = L->title_h + n * (L->row_h + L->row_gap) + L->footer_h + 4 * s;
        L->ph = want < avail ? want : avail;
        L->px = (w - L->pw) / 2;
        L->py = (h - L->ph) / 2;
        L->row_x = L->px + pad;
    }
    if (menu_page(m) >= MP_LEG_ITEMS && menu_page(m) <= MP_LEG_ENEMIES) {
        /* #149: the legend's pages are reading, not buttons: a line a little over the text's
         * height, so a phone shows a screenful (the panel keeps its size and its text scale) */
        int fh = MENUFONT_H * L->scale;
        L->row_h = fh + fh * (L->mobile ? 7 : 4) / 10;
        L->row_gap = L->mobile ? L->scale : 0;
    }
    L->list_y = L->py + L->title_h;
    L->list_h = L->ph - L->title_h - L->footer_h;
    L->nvis = L->list_h / (L->row_h + L->row_gap);
    if (L->nvis < 1) L->nvis = 1;
    int *top = &m->top[m->depth], c = m->cur[m->depth];
    if (!keep_top) {
        if (c < *top) *top = c;
        if (c >= *top + L->nvis) *top = c - L->nvis + 1;
    }
    int maxtop = m->nrows - L->nvis;
    if (maxtop < 0) maxtop = 0;
    *top = clampi(*top, 0, maxtop);
    L->top = *top;
}

int menu_row_rect(const MenuLayout *L, int i, int *x, int *y, int *w, int *h)
{
    int k = i - L->top;
    if (k < 0 || k >= L->nvis) return 0;
    *x = L->row_x; *y = L->list_y + k * (L->row_h + L->row_gap) + L->row_gap / 2;
    *w = L->row_w; *h = L->row_h;
    return 1;
}

int menu_quick_rect(const MenuLayout *L, int i, int *x, int *y, int *w, int *h)
{
    int rx, ry, rw, rh;
    if (!menu_row_rect(L, i, &rx, &ry, &rw, &rh)) return 0;
    *x = rx + rw - L->quick_w; *y = ry; *w = L->quick_w; *h = rh;
    return 1;
}

void menu_track(const MenuLayout *L, int i, int *x0, int *x1, int *y)
{
    int rx, ry, rw, rh;
    if (!menu_row_rect(L, i, &rx, &ry, &rw, &rh)) { rx = L->row_x; ry = L->list_y; rw = L->row_w; rh = L->row_h; }
    int vx = rx + rw - L->value_w;
    int gap = L->arrow_w / 3;
    *x0 = vx + L->arrow_w + gap;
    *x1 = rx + rw - L->arrow_w - gap;
    *y = ry + rh / 2;
}

int menu_track_value(const MenuLayout *L, const MenuItem *it, int i, int x)
{
    int x0, x1, y;
    menu_track(L, i, &x0, &x1, &y);
    if (x1 <= x0) return it->lo;
    long span = it->hi - it->lo;
    long v = it->lo + ((long)(x - x0) * span + (x1 - x0) / 2) / (x1 - x0);
    return clampi((int)v, it->lo, it->hi);
}

int menu_hit(const MenuLayout *L, const Menu *m, int x, int y, int *part)
{
    *part = MH_NONE;
    if (x < L->px || x >= L->px + L->pw || y < L->py || y >= L->py + L->ph) { *part = MH_OUTSIDE; return -1; }   /* #163 */
    if (L->mobile) {
        long dx = x - L->back_x, dy = y - L->back_y, r = L->back_r + L->back_r / 2;
        if (dx * dx + dy * dy <= r * r) { *part = MH_TITLE_BACK; return -1; }
    }
    for (int i = L->top; i < m->nrows && i < L->top + L->nvis; i++) {
        int rx, ry, rw, rh;
        if (!menu_row_rect(L, i, &rx, &ry, &rw, &rh)) continue;
        if (x < rx || x >= rx + rw || y < ry - L->row_gap / 2 || y >= ry + rh + (L->row_gap + 1) / 2) continue;
        *part = MH_ROW;
        int k = m->row[i].it->kind;
        if (k == MK_SPLIT && x >= rx + rw - L->quick_w) *part = MH_QUICK;   /* #160: the square (the gap before it is the row's) */
        if (k == MK_CHOICE || k == MK_SLIDER) {
            int vx = rx + rw - L->value_w;
            if (x >= vx && x < vx + L->arrow_w + L->arrow_w / 3) *part = MH_LEFT;
            else if (x >= rx + rw - L->arrow_w - L->arrow_w / 3) *part = MH_RIGHT;
            else if (k == MK_SLIDER && x >= vx) *part = MH_TRACK;
        }
        return i;
    }
    return -1;
}

void menu_scroll(Menu *m, const MenuLayout *L, int rows)
{
    int maxtop = m->nrows - L->nvis;
    if (maxtop < 0) maxtop = 0;
    m->top[m->depth] = clampi(m->top[m->depth] + rows, 0, maxtop);
}
