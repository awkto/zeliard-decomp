/* town.h — town.bin (ZELRES1[6] @6000) and the town maps.
 *
 * A different engine from the caverns: the map is a raw width x 8 grid, the
 * hero occupies two columns of rows 5-7, and there is no ring buffer, no
 * gravity and no combat.  Sources: src/town.c, docs/TOWN.md, tools/mdt2png.py
 * (--town).  Addresses in the comments are town.bin / gtmcga offsets. */
#ifndef ZEL_TOWN_H
#define ZEL_TOWN_H
#include <stdint.h>
#include <stddef.h>
#include "gfx.h"
#include "physics.h"

#define TOWN_ROWS      8
#define TOWN_MAX_W     384
#define TOWN_NPC_ROW   5            /* the row NPC markers live on (6C2B) */
#define TOWN_GROUND    7            /* the row walkability is read from (686E) */
#define TOWN_MARK      0xFD         /* NPC marker written into the grid */
#define TOWN_SCR_COLS  28           /* screen column c shows map column scroll_col + 4 + c */

typedef struct { uint8_t flags, dest, gfx, tileset; } TownExit;   /* C007, 4 bytes, no terminator */
typedef struct { uint16_t col; uint8_t dest; } TownDoor;          /* C009, 3 bytes, FFFF ends */
typedef struct { uint16_t col; uint8_t row, side, map; } TownCave;/* C00B, 5 bytes, indexed */
typedef struct {                                                  /* C00F, 8 bytes, FFFF ends */
    uint16_t col; uint8_t sprite, saved, anim, type, flags, script;
} TownNpc;

typedef struct {
    int       width;
    uint8_t   grid[TOWN_MAX_W][TOWN_ROWS];
    uint8_t   music, gfx, town_flags, tileset, town_id;
    uint16_t  start_col;                        /* C013, used by the death return (99F4) */
    char      label[24];
    uint16_t  label_ptr;                        /* C004: the {x4,y,xoff,len,chars} record itself */
    TownExit  exits[8];   int nexits;
    TownDoor  doors[16];  int ndoors;
    TownCave  caves[8];   int ncaves;
    TownNpc   npcs[32];   int nnpcs;
    uint16_t  range_min, range_max;             /* C011: walkers turn around here */
    uint16_t  patches;                          /* C015 */
    uint16_t  dlg_ptr[48]; int ndlg;            /* C00D: 0xFF-terminated scripts */
    uint8_t  *raw; size_t rawlen;
    int       index;                            /* 0 cmap .. 9 esmp; cur_map = 0x80 | index */
} TownMap;

/* cpat/mpat/dpat.grp (ZELRES2[33..35]): {u16 6, u16 off_block, u16 off_anim,
 * u8 type[], ..., 48-byte cells from 0x100} — docs/TOWN.md §4.1 */
typedef struct {
    Cell8   cell[256];
    uint8_t present[256];
    uint8_t sky[256][8][8];                     /* row 0-2 cells show the backdrop here */
    uint8_t block[16]; int nblock;              /* ground cells that stop the hero (686E) */
    uint8_t anim_from[32], anim_to[32]; int nanim;
    uint8_t type[256];                          /* the raw type byte [8006+cell] gtmcga 31F2 tests */
    int     index;
} TownTiles;

/* ympd.bin / ckpd.bin (ZELRES2[8]/[9]): the far-called backdrop painters
 * town.bin loads to (BASE+0x2000):3300 and calls with the video mode in AL
 * (docs/TOWN.md §4.3).  Both are RLE'd two-plane pictures, drawn by the
 * mode-4 entries ympd 0x34B8 / ckpd 0x37F3 with the pixel expanders 0x34F9 /
 * 0x383A (four colours 0,1,4,5 in the driver's `l<<3 | r` form):
 *   ympd  224x88 at (48,14) — the mountain panorama, no separate far strip;
 *   ckpd  224x72 at (48,30) plus a 112x16 far strip at (48,14) duplicated to
 *         (160,14), which is the one `GT_SCROLL_FAR_*` moves 4 px a step.
 * Both then paint the near ground strips (ympd 0x374E, ckpd 0x3548): 112x8 at
 * (48,142) and at (48,150), each duplicated to +112 px, and those are what
 * `GT_SCROLL_NEAR_*` moves 8 and 16 px a step.  The strips are stored here
 * unshifted; `town_render` rolls them by `scroll_col * {4,8,16} mod 112`. */
typedef struct {
    uint8_t back[320 * 200];        /* the static part, screen coordinates */
    int     back_y0, back_y1;       /* the rows `back` actually covers */
    uint8_t far14[16][112];         /* ckpd only */
    uint8_t near142[8][112], near150[8][112];
    int     has_far;
    int     index;                  /* 8 = ympd, 9 = ckpd, -1 = none */
    int     loaded;
} TownBackdrop;
/* `underground` = the map's town_flags bit 0 (ckpd) */
int town_load_backdrop(TownBackdrop *b, const char *dir, int underground);

/* mman/cman.grp (ZELRES2[29..30]): 5 sprites x 8 frames x 6 cell indices
 * (1-based), then 48-byte cells from 0x100 (docs/TOWN.md §4.2) */
typedef struct { uint8_t frame[5][8][6]; Cell2 cell[256]; int ncells; int index; } TownSprites;
/* tman.grp (ZELRES2[31]): 46 plain hero cells */
typedef struct { Cell2 cell[64]; int ncells; } TownHero;

int  town_load_map(TownMap *m, const char *dir, int index);
void town_free_map(TownMap *m);
int  town_apply_patches(TownMap *m, const uint8_t page[256]);   /* 6AED */
int  town_load_tiles(TownTiles *t, const char *dir, int index);
int  town_load_sprites(TownSprites *s, const char *dir, int index);
int  town_load_hero(TownHero *h, const char *dir);
const char *town_dialogue(const TownMap *m, int script);
/* town.bin 614E: VID_LABEL_TEXT(si = [C004]) — "Muralla Town" and friends */
const uint8_t *town_place_record(const TownMap *m);

typedef struct Town Town;
typedef void (*TownPresentFn)(Town *t);
/* --trace: town.bin 68ED, the frame boundary (docs/HARNESS.md §1); NULL normally */
typedef void (*TownFrameEndFn)(Town *t);
struct Shop;
struct SmoothOfs;
struct TextFont;

/* what a frame asked the shell to do (the original jumps out of the loop) */
enum { TOWN_NONE = 0, TOWN_TO_CAVERN, TOWN_TO_TOWN, TOWN_SHOP, TOWN_PAST_DOOR };

struct Town {
    TownMap     *map;
    TownTiles   *tiles;
    TownSprites *spr;
    TownHero    *hero;
    const TownBackdrop *back;       /* ympd/ckpd (may be NULL) */
    Game        *g;                 /* the shared player record (gold, hp, keys, page) */

    int      scroll_col;            /* [80] */
    /* The three backdrop strips are *rotated in place* in video memory by the
     * gtmcga vectors GT_SCROLL_FAR_* / GT_SCROLL_NEAR_* (3677/36F1, 3628/36A4),
     * 4 / 8 / 16 px per scrolling step.  There is no counter behind them: the
     * phase is simply how many steps have been rotated since the backdrop
     * painter last drew them, so it starts at 0 whenever a map is set up --
     * including an F7 restore into a town that is already scrolled, which is
     * where deriving it from `scroll_col` goes wrong (measured against a
     * DOSBox restore into Helada Town at column 86: the port was 52 / 104 / 96
     * px ahead, exactly `scroll_col * {4,8,16}`). */
    int      back_steps;            /* scrolling steps since the backdrop was painted */
    int      hero_scr_col;          /* [83] 0..0x1B; -1 / 0x1C = off the left / right edge */
    uint8_t  hero_flags;            /* [C2] bit0 facing left */
    uint8_t  hero_anim;             /* [E7] 0..3 walk, 4 = back view */
    uint8_t  was_idle;              /* 7C4B */
    uint8_t  dirs, buttons, btn1_edge, btn2_edge;
    uint8_t  sfx_request;           /* FF75 */
    unsigned frame_no;
    int      dissolve;              /* [2040] in progress (#118): passes 0..dissolve-1 are applied over the redrawn frame */
    int      dsv_pic;               /* set while a dissolve pass is presented: no input, a dsv_*.png under --trace */
    char     message[512];          /* the dialogue text the box would show */
    int      action, action_arg;    /* TOWN_* */
    TownPresentFn present;
    void (*side)(struct Town *t, int kind, unsigned arg, unsigned ticks);   /* #119: as Game.side (physics.h) */
    TownFrameEndFn frame_end;       /* --trace: the 68ED boundary hook */
    void    *user;
    /* the shop overlay currently swapped into A000 (town.bin 6E7E) — while it
     * is set the shop owns the screen and the frame loop */
    /* the dialogue box (town.bin dialogue_run 63C5) while it is up: the box
     * geometry and the lines currently visible in it.  The renderer replays
     * them with the proportional font every frame. */
    struct {
        int  active, x8, y, w4, h, marker, nvis;
        char line[8][80];
        /* the yes/no widget dialogue opcodes 0x81 / 0x89 open (6655 / 66AD):
         * town.bin's own 74D3 yes_no_prompt, which the shops call through
         * vector [6008].  Only the geometry differs between the two. */
        int  menu_n, menu_row, menu_x4, menu_y, menu_w4, menu_h;
        int  menu_ix4;              /* [FF54] x - window x: 1 (74D3) or 2 (670E) */
        /* the original draws the widget once and never takes it down: when
         * it closes, the next script's box (63C5) is drawn over it and what
         * sticks out stays on screen until the dialogue's 6396 restore. */
        int  menu_left;
        /* 63C5 sets [E7] bit 0 but only a town frame (68AC) redraws the hero:
         * until one runs the screen keeps the pose of the last frame (+1; 0 = none) */
        int  hero_shown;
        const char *menu_item[2];
    } dlg;
    int      dlg_forced;            /* 7C54: an auto-talk script cannot be cancelled */
    /* gtmcga's screen copy at BASE:E000, map rows 0-2 only (the rows whose
     * cells cycle, docs/TOWN.md §4.1): GT_FLUSH (3051) redraws a cell only
     * where the map byte differs from it, and only a redrawn cell advances
     * its off_anim cycle.  0xFE = redraw (61A5 / 63AB / 6920 / 6ED4). */
    uint8_t  scr_copy[TOWN_SCR_COLS][3];
    int      quit;                  /* port: the shell wants out of a blocking box */

    struct Shop *shop;
    /* select.bin, swapped in on Enter (town.bin 68F3); while it is set the
     * status screen owns the screen and the frame loop */
    struct Status *status;
    uint8_t  menu_key;              /* FF18 bit0 (Enter) */
    uint8_t  last_ascii;            /* FF29: the last key's ASCII (INT 9); only kenjpro's name entry reads it */
    uint8_t  menu_debounce;
    const struct ItemPics *pics;    /* itemp.grp, shared with the status screen */
    const struct TextFont *font;    /* font.grp, shared with the shops */
    const char  *dir;               /* the game directory, for the overlays */
};

/* --- wait-loop boundaries (docs/HARNESS.md §1/§6, #64) --------------------
 * The shops, the yes/no widget, the text pages and the status screen have no
 * frame: they spin on idle_poll / int 61h until a key arrives.  Under --trace
 * their boundary is the loop's poll site, taken on the first poll after the
 * loop's entry (`armed`) and then at the first poll once 4*speed kernel ticks
 * have passed since the previous boundary of any kind.  Work between polls
 * that reads no input (text, the 40-tick cursor animation, timed waits) takes
 * no boundary however long it is.  One clock per machine, like FF1B: the
 * frame boundaries reset it too.  `fn` is NULL unless --trace installed it,
 * and then nothing here does anything. */
#define WAIT_TICKS 20                       /* 4*speed at speed 5 */
typedef void (*WaitBoundaryFn)(Game *g, Town *t, const char *site);
typedef struct { WaitBoundaryFn fn; unsigned ticks; int armed; } WaitClock;
extern WaitClock wait_clock;
static inline void wait_arm(void)  { wait_clock.armed = 1; }
static inline void wait_tick(void) { wait_clock.ticks++; }
static inline void wait_reset(void) { wait_clock.ticks = 0; wait_clock.armed = 0; }
/* the poll at `site`: emit a boundary if the rule says so (1 = one was taken).
 * `t` = NULL for a loop running under fight.bin (the cavern status screen). */
int  wait_poll(Game *g, Town *t, const char *site);
/* an unconditional boundary at `site` (select.bin, which has no time base) */
void wait_boundary_now(Game *g, Town *t, const char *site);

void town_init(Town *t, TownMap *m, TownTiles *ti, TownSprites *s, TownHero *h, Game *g);
/* E000 = FE: the next GT_FLUSH redraws every cell (61A5 / 63AB / 6920 / 6ED4) */
void town_force_redraw(Town *t);
/* 7DE1: put the hero on map column `col` (scroll clamped to the map ends) */
void town_place(Town *t, int col, int face_left);
/* one iteration of the 61FC main loop; sets t->action when it wants to leave */
void town_step(Town *t);
/* 61B1: the entry frame (68AC) every town entry runs before the 61FC loop */
void town_entry_frame(Town *t);
void town_walk_in(Town *t);       /* 61B4: underground town, entered from a cavern */
/* 68AF: a frame without the NPC update and without waiting (FF1A preset to
 * 0x28): the "tail" frames after a door, an edge exit, the status screen and
 * a shop (6EE6) */
void town_tail_frame(Town *t);
int  town_hero_col(const Town *t);                  /* scroll_col + hero_scr_col + 4 */
/* the town position inside the save page ([80]/[83]/[C2]/[E7]/[C4]): pushed
 * before kenjpro A862 writes NAME.USR, pulled after town.bin 7592 reads one */
void town_page_push(Town *t);
void town_page_pull(Town *t);

int  town_cell_walkable(const Town *t, uint8_t v);  /* 686E */
void town_npc_update(Town *t);                      /* 6B1C */
void town_npc_markers_reset(Town *t);               /* 6C2B */
/* 635A/63C5: open the box for `script` and run it to the end.  Blocks on
 * t->present exactly as the original blocks on its frame loop. */
void town_dialogue_run(Town *t, int script, int face_left);
/* render one 320x200 MCGA frame (playfield rows at y 78..141) */
void town_render(uint8_t *fb, const Town *t);
/* Smooth scrolling (#127): offsets town_render draws the map, strips, NPCs and hero at; NULL = off */
void town_set_smooth(const struct SmoothOfs *ofs);
void town_set_bg_only(int on);      /* split step (#143): town_render stops after the backdrop and tiles; 0 = off (the default) */
/* is NPC i drawn (its marker is down) and where: its screen column, possibly just off either edge */
int  town_npc_screen_col(const Town *t, int i, int *sc);
/* 6E9B: run the eight passes of [2040] over the town screen, one presented frame each (the
 * original's pass time is its CPU's; one frame, 84 ms at the default speed, makes the ~0.7 s
 * a period machine took).  Leaves t->dissolve = 8, so the town stays black until the caller
 * clears it (the shop's own screen takes over at once). */
void town_dissolve(Town *t);
/* the same eight frames with the playfield black from the first (first = 8): 6191, where the
 * death return dissolves a town screen nothing has drawn yet -- the cavern's own 99A8 left it black */
void town_dissolve_from(Town *t, int first);

#endif
