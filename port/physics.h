/* physics.h — the fight.bin hero/camera model (docs/FIGHT.md §2, §4, §5).
 * Everything is cell-granular: the ring is 36 x 64 cells, the hero is a 3x3
 * sprite whose solid body is the middle column, the world scrolls under him. */
#ifndef ZEL_PHYSICS_H
#define ZEL_PHYSICS_H
#include <stdint.h>
#include <stddef.h>
#include "map.h"
#include "gfx.h"

/* The ring's geometry is a function of one per-map value, E = the columns
 * added on each side (issue #126, docs/WIDESCREEN.md §5, §8.2, §8.3).  Nothing
 * reads a width literal: the sim goes through ring_w(g), hero_rcol(g),
 * edge_hi(g, k) etc. below, which give the original's constants back while E
 * is 0.  E is Game.wide, set at every map entry (game_place) from the
 * requested Game.wide_req by game_wide_for_map(): 0 unless the player's wide
 * view asks for it (step 5: WIDE_E_MAX, the map's largest E) or a debug run
 * (ZEL_RING_EXTRA) does. */
#define RING_H    64
#define RING_W_OF(e)       (36 + 2 * (e))         /* the ring stride: 0x24 */
#define VIEW_COLS_OF(e)    (28 + 2 * (e))         /* screen columns: 0x1C */
#define HERO_COL_OF(e)     (12 + (e))             /* the hero's pinned screen column [83]: 0x0C */
#define HERO_RCOL_OF(e)    (HERO_COL_OF(e) + 5)   /* his body's ring column: 0x11 */
#define RING_W_ORIG        RING_W_OF(0)
/* E000 as the original lays it out: 2304 bytes of stride 36.  The trace keeps
 * this layout (it never sees a wide ring, §5); the savestate writes it for E 0. */
#define RING_SIZE_ORIG     (RING_W_ORIG * RING_H)
/* The widest E: 17 columns each side, a 70-column ring whose *view*
 * (VIEW_COLS_OF(17) = 62) is the wide view's zoom-out 2 (62 columns, §8.1):
 * so that picture is live to its edges and the ring keeps the original's 4
 * hidden columns each side beyond it, where the ring edge rules live (the
 * spawn band, the ai_step / fixture / door-arch edges, a column scrolling in),
 * all off screen as in the original (§8.4). */
#define WIDE_E_MAX         17
/* A map takes E only if it is at least this wide; a narrower one takes the
 * largest E it can (WIDE_E_FOR_W), boss maps and rooms take 0.  The `+ 5` keeps the door arches'
 * "off the ring" test (78DD/7981: ring column > ring_w + 3) unambiguous: a
 * column one left of the ring must not wrap round to look like one on its
 * right, the same margin the original has on its narrowest map (MP90, 42 = 36 + 6). */
#define WIDE_MIN_MAP_W(e)  (RING_W_OF(e) + 5)
#define WIDE_E_FOR_W(w)    ((w) < WIDE_MIN_MAP_W(0) ? 0 : ((w) - WIDE_MIN_MAP_W(0)) / 2)
/* the widest stride the storage holds; the live part is ring_size(g) */
#define RING_STRIDE_MAX    RING_W_OF(WIDE_E_MAX)
#define RING_CAP           (RING_STRIDE_MAX * RING_H)
#define SCREEN_COLS 28
_Static_assert(RING_W_OF(0) == 36 && RING_SIZE_ORIG == 2304 && VIEW_COLS_OF(0) == 28 && VIEW_COLS_OF(0) == SCREEN_COLS &&
               HERO_COL_OF(0) == 0x0C && HERO_RCOL_OF(0) == 0x11 && RING_W_OF(0) - 1 == 0x23 &&
               VIEW_COLS_OF(0) + 4 == 0x20 && RING_W_OF(0) <= RING_STRIDE_MAX && RING_STRIDE_MAX == 70 &&
               WIDE_MIN_MAP_W(0) <= 42,
               "#126: the default (E = 0) ring geometry is the original's");
#define SCREEN_ROWS 19

#define DIR_UP 1
#define DIR_DOWN 2
#define DIR_LEFT 4
#define DIR_RIGHT 8

#define FACE_LEFT 1
#define WALKING   2

#define V_GROUND 0x00
#define V_RISE   0xFF
#define V_FALL   0x7F
#define V_KNOCK  0x80

#define DOOR_CELL 0x4A

#define MAX_OBJS 128            /* ED20 has 128 saved cells, so 128 markers max */
#define MAX_SHOTS 31            /* EB80 holds 31 live projectiles (8611) */

/* EB80: a 13-byte enemy projectile (docs/FIGHT.md §6, src/fight.c struct shot).
 * `col`/`row` are *ring* coordinates; the shot moves one cell per frame. */
typedef struct {
    uint8_t  col;               /* +0  ring column; 0 = dead, 0xFF = end of list */
    uint8_t  row;               /* +1  ring row */
    uint8_t  cell;              /* +2  bank cell; bits 6-7 pick the anim mask {0,1,3,7} (83D7) */
    uint8_t  age;               /* +3 */
    uint8_t  life;              /* +4  dies at age >= life unless flags & 0x40 */
    uint8_t  flags;             /* +5  bits0-2 direction, 0x08 through walls, 0x40 scripted */
    uint8_t  damage;            /* +6 */
    uint16_t drawn;             /* +7  screen ptr | 0x8000 while drawn (port: 0/1) */
    const uint8_t *script;      /* +9  direction byte per age, 0xFF ends the shot (85F2) */
    uint8_t  last_col, last_row;/* +B, +C */
} Shot;

/* EB15: one of the hero's four spell sprites (884D/88A8/88F8) */
typedef struct {
    uint16_t col;               /* +0  map column (0xFFFF = end of list) */
    uint8_t  row;               /* +2  ring row */
    uint8_t  dir;               /* +3  bit0 1 = moving right; bit7 = hit something (8AF2) */
    uint8_t  age;               /* +4  only record 0 is counted for multi-sprite spells */
    uint8_t  anim;              /* +5  0..2 */
    uint8_t  rcol, srow;        /* +6, +7 */
    uint8_t  live;              /* port: 0 once the record is retired (col high byte 0xFF) */
} Magic;

/* EB60: one of the four orbiting spheres (86FC), 7 bytes */
typedef struct { uint8_t phase, speed, hits; } Orb;

/* The boss protocol (docs/ENEMIES.md §1/§3).  A boss overlay is called once
 * per frame instead of the per-enemy pass (8D1D) and rebuilds the whole C010
 * list from its own part buffer; the `[A002]` info block below is read by
 * fight.bin at 6150/6162/6FE1/71E1. */
typedef struct Boss {
    int      active;                /* the map's AI overlay is a boss overlay */
    int      index;                 /* 9CBC request index (1 CRAB, 3 TAKO, ...) */
    uint16_t info;                  /* [A002] */
    /* the info block */
    uint16_t start_col; uint8_t start_row;
    uint16_t hp0;                   /* +3  initial HP = the bar's full value */
    uint16_t exp;                   /* +5 */
    uint8_t  cam_col;               /* +7  hero screen column (6FE8) */
    uint8_t  knock_left;            /* +8  -> 9F01 */
    uint16_t name_ptr;              /* +9  -> {u8 x4, u8 y, u8 xoff, u8 len, chars} */
    uint8_t  name_x4, name_y, name_xoff;   /* that record's own position (6162) */
    uint16_t almas;                 /* +B  the award feeds 917C, the almas adder */
    char     name[24];
    /* live state */
    uint16_t col; uint8_t row;      /* the boss's top-left map cell */
    uint16_t hp;
    uint8_t  death_cnt;
    uint8_t  parts;                 /* parts placed this frame */
    uint8_t  part_hit;              /* CRAB A7DD etc.: a hit landed this frame, so
                                     * every part is emitted with `hit` bit 5 set */
    uint8_t  ported;                /* 1 = a line-by-line overlay port (all eleven) */
    /* per-overlay private state (only one boss is ever live) */
    uint8_t  pose, walk_dir, parity, u1, u2, u3, u4, u5, u6, u7, u8_, u9;
    uint8_t  st[24];                /* the overlay's own byte variables */
    uint16_t sw[4];                 /* ... and word variables */
    unsigned hits_taken;            /* port counter, for the tests */
} Boss;

struct AiOverlay;

typedef struct Game Game;

/* one rendered frame: main loop presents the frame, waits 4*speed ticks and
 * refreshes g->dirs.  Called once per frame() (ladder climbs render 1-2 per step). */
typedef void (*PresentFn)(Game *g);
/* #119: a loop of the original that waits on the timer (or a CPU delay) and draws without passing a trace
 * boundary -- the video dissolve, a timed wait.  `kind` SIDE_*, `arg` the original address the harness names
 * it by, `ticks` how long the screen stays up in real time on top of what the caller presented (236.7 Hz ticks).  The front end draws the screen as it is and, under --trace --png-every, writes
 * side_<next boundary>_<k>_<tag>.png (the oracle writes the same, docs/HARNESS.md); in real time it shows
 * it for the original's duration.  NULL when nothing listens (tests). */
enum { SIDE_WAIT = 1,       /* the screen at the end of a timer wait: tag w<arg> (the cmp [FF1A] of the loop) */
       SIDE_SNAP,           /* remember the screen as it is: the base of a later SIDE_FADEIN with arg 739A */
       SIDE_BURST,          /* spell 7 (gfmcga 42F7): the flash and the 54 rectangles over the SIDE_SNAP screen, tag w4471 after each */
       SIDE_FADEIN,         /* gfmcga 4192: the 8-pass fade-in redraw of a boss map over the encounter card, tag w41D9 */
       SIDE_SHOW            /* #133: a shop's screen changed or a sound is due at ISR tick `arg` of the shop: show it at that tick's real time (no trace picture) */
};
typedef void (*SideFn)(Game *g, int kind, unsigned arg, unsigned ticks);
/* the differential harness (docs/HARNESS.md §1): called at the port's
 * equivalent of fight.bin 717F, the frame boundary -- after the frame's logic,
 * drawing and second-half passes (7133..7147), before the 718C death test.
 * NULL unless `--trace` is on. */
typedef void (*FrameEndFn)(Game *g);
/* door transition (docs/FIGHT.md §8): return 1 if the caller switched maps */
typedef int (*DoorFn)(Game *g, const Door *d);
/* hand-off to the town engine (99E0 / 72D9): `col` < 0 means "use the map's
 * own start column"; `died` is the sage path.  Return 1 when the shell took
 * over, 0 to fall back to restarting in the cavern. */
typedef int (*TownFn)(Game *g, int town_index, int col, int died);
/* 72F1 post_boss_transition: reload the level record's +6/+7 AI and enemy
 * banks (the shell owns the resource cache).  Return 1 on success. */
typedef int (*PostBossFn)(Game *g, int post_ai, int post_enemies);

struct Game {
    const Map     *map;
    const Tileset *tiles;
    uint8_t  ring[RING_CAP];        /* E000: row-major, stride ring_w(g) (36 + 2E); ring row == map row; the live part is the first ring_size(g) bytes.
                                     * Nothing may be declared between ring[] and bg_ring[] but the four render fields below: a ring read
                                     * past the live ring sees them (ring_peek, the `ring tail`, §8.3). */
    uint8_t  hero_drawn_ok; int hero_drawn_row, hero_drawn_col;   /* [4FED]: where 70D4 last drew the hero */
    uint8_t  sword_blk_ok;  int sword_blk_row,  sword_blk_col;    /* [4FED] as 7047's 3E34 saw it (previous frame's) */
    uint8_t  bg_ring[RING_CAP];    /* the ring as 710F [3000] (gfmcga 302C) draws the background at 3159, i.e. before 315C animates each cell: render.c draws the background from this, so it lags only this frame's 315C step.  Refreshed from ring at the top of frame_7094 (after 6F9B's simulation, before the draw). */

    /* player record 0049-00E8 */
    int      scroll_col;            /* [80] map column in ring column 0 */
    uint8_t  scroll_row;            /* [82] ring row on screen row 0 */
    uint8_t  hero_scr_col;          /* [83] */
    uint8_t  hero_scr_row;          /* [84] */
    uint8_t  hero_flags;            /* [C2] bit0 facing left, bit1 walking */
    uint8_t  hero_anim;             /* [E7] 0x80 idle, walk frames & 0x7F, 0 jump pose */
    uint8_t  hero_dead;             /* [E8] */
    uint8_t  shoes;                 /* [9E] */
    uint8_t  shield;                /* [93] */
    uint16_t hp, max_hp;            /* [90], [B2] */

    /* FF00 page */
    uint8_t  hero_map_row;          /* FF35 */
    uint8_t  hero_hidden;           /* FF37 */
    uint8_t  crouching;             /* FF38 */
    uint8_t  on_ladder;             /* FF39 */
    uint8_t  hero_entering;         /* FF3A */
    uint8_t  vstate;                /* FF3D */
    uint8_t  conveyor;              /* FF42 */
    uint8_t  hero_hit_flash;        /* FF36 */

    /* fight.bin locals 9F00.. */
    uint8_t  hero_home_row;         /* 9F00 */
    uint8_t  fall_rows, rise_rows;  /* 9F08, 9F09 */
    uint8_t  crouch_release;        /* 9F0A */
    uint8_t  diag_jump;             /* 9F0B */
    uint8_t  conveyor_kick;         /* 9F0C */
    uint8_t  max_rise;              /* 9F0D */
    uint8_t  hero_hit;              /* 9F14 */
    uint8_t  on_updraft;            /* 9F15 */
    uint8_t  conveyor_phase;        /* 9F16 */
    uint8_t  on_hazard;             /* 9F17 */
    uint8_t  regen_tick;            /* 9F18 */
    uint8_t  door_msg_latch;        /* 9F19 */
    uint8_t  ice_slide, ice_steps;  /* 9F20, 9F21 */
    uint8_t  walk_dir;              /* 9F22 */
    uint8_t  slide_dir;             /* 9F23 */
    uint8_t  prev_facing;           /* 9F24 */

    /* enemies: the live copy of the map's C010 table (docs/FIGHT.md §7) */
    MapObj   obj[MAX_OBJS];
    int      nobj;
    uint8_t  under_sprite[MAX_OBJS];   /* ED20 */
    uint8_t  obj_index;                /* FF4A */
    /* BASE:C000-DFFF as the kernel's raw map loads leave it: every cavern map
     * is loaded over the last one without clearing, so the bytes past a short
     * map's end are the previous map's.  Boss overlays build their part
     * records from [C010] on and write only +0..+6 (CRAB A69B..A6CA), so in a
     * boss room (MP1D: [C010] = C236, the file is 0x238 bytes) +7..+F of each
     * part are those leftovers (#71).  `c000_objs` = [C010] - C000. */
    uint8_t  c000[0x2000];
    uint16_t c000_objs;
    const struct AiOverlay *ai;        /* eai1..8 tables */
    const EnemyGfx         *egfx;      /* enp1..8 cells */

    /* player record (docs/STATE_PAGE.md) */
    uint8_t  level;                 /* [8D] strength term of the damage formulas */
    uint16_t exp;                   /* [8E] */
    uint32_t gold;                  /* [85..87] */
    uint16_t almas;                 /* [8B] */
    uint8_t  sword;                 /* [92] 1..6 */
    uint16_t shield_hp;             /* [94] */
    uint8_t  keys, lion_keys;       /* [98], [99] */
    uint8_t  hero_crest;            /* [9C] */
    uint16_t hp_regen_pending;      /* [C6] */
    uint8_t  attack_bonus;          /* [E4] */
    /* not game state: which HUD counter troughs ([2004] bh 0xAA / 0xC6) are on
     * screen — bit 0 magic, bit 1 shield.  Drawn by town.bin 610F/6127 at a
     * town entry, kenjpro A958 / armrpro A69A on a purchase; nothing clears the
     * HUD strip, only fight.bin 761F's grey fill when the shield breaks. */
    uint8_t  hud_panels;

    /* combat state (FF page + 9F0E..) */
    uint8_t  attacking;             /* FF43 */
    uint8_t  attack_type;           /* FF45 0 slash, 1 upward, 2 down-thrust */
    uint8_t  attack_var;            /* FF46 swing frame */
    uint8_t  thrust_latch;          /* FF47 */
    uint8_t  buttons;               /* INT 61h AH: bit0 sword, bit1 magic */
    uint8_t  btn1_edge;             /* FF1D */
    uint8_t  hit_side[4];           /* 9F0E..9F11 */
    uint16_t contact_damage;        /* 9F12 */
    uint8_t  sfx_request;           /* FF75, consumed by sound_request() */
    struct Tear *tear;              /* rokademo: the Tear cutscene owns the screen */

    /* projectiles / magic / orbs (docs/FIGHT.md §6, shots.c) */
    Shot     shots[MAX_SHOTS + 1];
    uint8_t  projectile_count;      /* 9F1F */
    Magic    magic[4];
    Orb      orbs[4];
    uint8_t  magic_sel;             /* [9D] 1..7 */
    uint8_t  magic_count[7];        /* [AB] */
    uint8_t  magic_max[7];          /* [B4] */
    uint8_t  casting;               /* FF3C */
    uint8_t  magic_active;          /* FF3E */
    uint8_t  cast_timer;            /* 9F2B */
    uint8_t  magic_hit_any;         /* 9F2A */
    uint8_t  magic_extra_frame;     /* spell 7's 8954..896B ends in `jmp 6F9B`: one more whole frame, then back to the caller (not saved: it never outlives a game_step) */
    uint8_t  btn2_edge;             /* FF1E */
    unsigned magic_casts, shots_fired;  /* port counters for the tests */
    uint8_t  heat_timer;            /* 9F25 */
    uint8_t  gf_frame;              /* gfmcga [4FFF]: +1 per [3000] draw; its parity paces the cell animation (enemy.c cell_anim) */
    uint8_t  boss_map;              /* FF34  level record flags bit7 */
    uint8_t  boss_room;             /* 00E6  level record flags bit6 */
    uint8_t  boss_cutscene;         /* FF2E */
    uint8_t  boss_dying;            /* FF2F */
    uint8_t  boss_defeated;         /* FF30 */
    /* EDA0: the boss-death sparks of gfmcga 3729/379B, {x, y, life, kind}
     * records ended by 0xFF; 71DA pays the rewards only once the list is empty.
     * `boss_state` is its first byte (FF = empty), spark[] the rest. */
    uint8_t  boss_state;
    uint8_t  spark[0x81];
    uint8_t  spark_drawn[0x81];     /* port: the list as 379B drew it this frame (render.c) */
    uint8_t  boss_knock_left;       /* 9F01 */
    uint8_t  post_boss_pending;     /* 9F1E */
    uint8_t  loop_restart;          /* port: 72F1 jumped to 6042, the rest of the 629C pass is skipped */
    uint8_t  boss_intro;            /* 9F26 */
    unsigned encounter_frames;      /* 60E6: the 6 flashes of the encounter card */
    const uint8_t *old_screen;      /* the screen SIDE_SNAP kept (the front end's buffer), or NULL: the Tear scene plays over it (#119) */
    struct { int8_t sc, sr; uint8_t cell, bgv, spr; } shot_pic[MAX_SHOTS + 1];  /* the projectile cells 8366 left on the screen (713B): still there at the next 712D, see render.c */
    uint8_t  shot_pics;
    uint8_t  mid_pic;               /* render_frame draws the half-way picture (fight.bin 712D) while the blade is out, see render.c */
    uint8_t  drawn_attacking, drawn_attack_var, drawn_cast_timer;   /* the blade as the last present drew it (7147 advances it after): the SIDE_SNAP picture (#119) */
    uint8_t  fade_card;             /* render only: draw the card up (the base the fade-in passes work over, #119) */
    Boss     boss;
    PostBossFn post_boss;
    uint16_t rng;                   /* kernel [11A] KRN_RANDOM source (FF1B) */
    unsigned rng_calls;             /* krn_random calls so far (the harness traces it per frame) */
    uint8_t  harness_rng;           /* 1 = docs/HARNESS.md §3: pure LCG, no per-frame +20 stir */
    unsigned deaths;                /* hero deaths (the port restarts at the entry) */
    uint8_t  death_anim;            /* 9F28 */
    uint8_t  death_anim_b;          /* 9F29 the blink counter of the 9972 loop */
    uint8_t  death_phase;           /* 98FC's loops: 1 = 9929 (body falls), 2 = 9948, 3 = 9993 */
    int      dissolve, dsv_pic;     /* [2040] over the cavern screen (99A8, #118): passes applied / a pass is being presented */
    uint8_t  death_blink;           /* 9990 CX: the 30 frames of the last blink */
    int      entry_col, entry_row;  /* where hero_die() puts him back */
    uint8_t  entry_face;
    char     player_name[9];        /* FF6C..FF73: the NAME.USR base name */
    uint8_t  town_map;              /* [C5] the town to return to, default 0x81 = Muralla */
    uint8_t  fix_feather;           /* port option (#150, off = the original): the Kioku Feather goes to the
                                     * furthest sage spoken to instead of [C5]; see game_feather_map() */
    uint8_t  cur_map;               /* [C4] */
    uint8_t  jashiin_defeated;      /* [49] */
    TownFn   on_town;

    /* fixtures: the live copy of the map's A/B/C lists (they move) */
    Fixture  fix[256];
    int      nfix;
    uint8_t  fixture_anim;          /* 9F07 */

    /* the STDPLY player-record page, for the C00C patch conditions (6BFC) */
    uint8_t  page[256];

    /* the status / inventory screen (select.bin -> status.c, docs/TOWN.md §12).
     * fight.bin 7202 runs it on the menu key and warps to town when the
     * overlay leaves 8 (the Kioku Feather) in menu_result [FF4B]. */
    uint8_t  menu_key;              /* FF18 bit0 (Enter) */
    uint8_t  menu_debounce;         /* 9EF5 */
    uint8_t  menu_result;           /* FF4B */
    struct Status         *status;  /* set while the screen owns the frame loop */
    const struct TextFont *font;    /* font.grp, shared with the town and the shops */
    const struct ItemPics *pics;    /* itemp.grp icon sections */
    const struct ScreenFrame *screen; /* mole.bin: the boot-time stone frame + HUD panel */
    const struct EncounterCard *encnt; /* encnt.grp: the boss-room "!" card */
    uint8_t  walk_then_intro;       /* a door into an [E6] room: the 7C6E walk-in first, then 61A8 (#117) */
    uint8_t  walk_then_die;         /* [49] set: 6266 kills the hero on the restart after the walk-in (#113/#117) */
    uint8_t  walk_variant;          /* AL of the walk-in backdrop's gfmcga [301E] call: the door letter & 7, 0 from a town (7A6F) */
    const uint8_t *walk_place;      /* the HUD place record still on screen during the walk-in (the map just left; 6185 draws the new one later) */
    const struct CaveMouth *mouth;  /* roka.grp: the cave-mouth backdrop behind the walk-in (7C6E) */

    /* messages (7210/73E0): a box stays up for 32 frames */
    uint8_t  msg_timer;             /* 9EED */
    uint8_t  msg_box;               /* 9EEF */
    uint8_t  score_clock, ff21;     /* audio_clock_*: [FF21] as the game sees it (0 = no clock: the gate is open) */
    uint8_t  boss_text;             /* MAO1's A376 line: the same box drawn by video [2000]/[202A] without touching 9EED/9EEF */
    uint16_t msg_x;                 /* text x of the 73E0 box (record x + 0x3A) */
    /* the 208x16 box region frozen at the last box-free frame: the original's
     * 7210 writes 0xFC into the E900 screen copy so gfmcga 312E never redraws
     * those cells while the box is up (render.c) */
    uint8_t  msg_bg[208 * 16];

    /* the 26-frame walk-in after a map transition (7C6E) */
    int      walk_in;               /* frames left */
    int      walk_in_x;             /* pixel x of the sprite */
    int      walk_in_dir;           /* +8 / -8 px per frame */

    /* port side */
    uint8_t  wide;                  /* #126 E: the columns the ring has on each side beyond the original's, for this map (ring_extra) */
    uint8_t  wide_req;              /* the E asked for (the wide view: WIDE_E_MAX; a debug run: ZEL_RING_EXTRA); game_place derives `wide` from it per map */
    uint8_t  dirs;                  /* INT 61h AL: current direction bits */
    /* #154 Modern controls: a runtime switch, never saved (savestate.c does not write either field).
     * modern_jump 0 is the original's path, untouched.  With it set, hero_input jumps on `jump` alone
     * and a lone UP only enters doors, climbs ladders and rides elevators (see hero_input). */
    uint8_t  modern_jump;
    uint8_t  jump;                  /* ...the JUMP input, a level like dirs (read only under modern_jump) */
    unsigned frame_no;              /* rendered frames */
    unsigned hazard_frames;         /* frames spent on hazard tiles (damage is stubbed) */
    PresentFn present;
    SideFn side;                    /* #119: loops with no boundary (SIDE_*); NULL normally */
    FrameEndFn frame_end;           /* --trace: the 717F boundary hook (NULL normally) */
    /* the top of every main-loop pass (game_step), before anything moves: the
     * autopilot keeps a copy of the state here so it can replay the pass up to
     * the boundary it is asked at and predict a move from the live state
     * (nav.c, "live prediction", #90).  NULL normally. */
    void    (*step_begin)(Game *g);
    DoorFn    on_door;
    void     *user;
    char      message[64];          /* last game message ("Can't open this door.") */
};

void game_init(Game *g, const Map *m, const Tileset *t);
/* place the hero's top-left at map (col,row): the fight.bin entry model
 * (scroll_col = col-16, scroll_row = (row - row_bias) & 63, hero on screen (12, row_bias)) */
void game_place(Game *g, int col, int row, int face_left);
/* fight.bin 729C -> 99E0: the map the Kioku Feather sends the hero to.  The
 * original reads [C5], which nothing but the ending ever writes, so it is
 * always Muralla (0x81).  With g->fix_feather (#150) it is the town of the
 * last sage in game order whose [E5] bit is set; [C5] when none is. */
uint8_t game_feather_map(const Game *g);
void c000_load(Game *g);
void game_ring_refill(Game *g);    /* 6C98 */          /* Game.c000: write the old records back, load g->map over it */
void game_town_entry_reset(Game *g);   /* 79DC: fight.bin's locals on the way in from town */
/* switch maps through a door (7DC1 scroll_to_entry) */
void game_enter(Game *g, const Map *m, const Tileset *t, int dest_col, int dest_row, int face_left);
/* 61A8: the [E6] boss-room walk-in camera (scroll_col 0x29, hero 5 columns in) */
void game_boss_room_intro(Game *g);
/* one iteration of the 629C main loop (renders one frame, more while climbing) */
void game_step(Game *g);
void game_force_death_check(Game *g);                   /* 6266 */
/* the initial frame() call before the loop (6254) */
void game_first_frame(Game *g);

/* helpers shared with the renderer / tests */
int  game_hero_cell(const Game *g);                /* ring index of the hero's top-left */
/* 695A/6B76's own floor test (the ring cell under his body column, plus the
 * one-cell-gap walk-over and the sprite he may be standing on) */
int  game_hero_has_floor(const Game *g);
int  game_hero_map_col(const Game *g);
int  game_hero_map_row(const Game *g);
int  game_win(const Game *g);                      /* ring index of screen (0,0) */
uint8_t game_ring_cell(const Game *g, int scr_col, int scr_row);   /* screen cell (28x19) */
void game_signs_draw(Game *g);                                       /* 78DD: the door arches into the ring (#119) */
uint8_t game_bg_cell(const Game *g, int scr_col, int scr_row);     /* the same cell as 302C's 3159 draw saw it (bg_ring) */
int  game_passable_wall(const Game *g, uint8_t v);
int  game_passable_body(const Game *g, uint8_t v);
int  game_cell_hazard(const Game *g, uint8_t v);  /* 73C0: one of the tileset's 4 hazard cells */
int  game_ring_index(const Game *g, uint8_t row, uint8_t col);     /* 6D6E ring_addr */
void game_message_tick(Game *g);                                   /* 7210: the message box's close timer */
int  game_ring_add(const Game *g, int p, int delta);              /* 6D82/6D8E wrap */
int  game_push_hero(Game *g, int left);      /* 66A5 / 684C try_move; 1 = blocked */
void game_knock_fall(Game *g);               /* 64A2: one row of fall after a knockback */
void game_message(Game *g, const char *text, int x);   /* 73E0: show a message box for 32 frames */
void game_message_idx(Game *g, int idx);     /* 73E0 with a 9A1E table record's x */
const char *fight_message(int idx);          /* the 9A1E text table */
int fight_message_x(int idx);                /* the record's x, +0x3A (the pixel the text is drawn at) */
/* fight.bin 9A1E message indices */
enum { MSG_GOLD50, MSG_GOLD100, MSG_GOLD500, MSG_GOLD1000, MSG_KEY, MSG_RECOVERED,
       MSG_RECOVERED_FULL, MSG_SHIELD_BROKEN, MSG_DOOR_LOCKED, MSG_BOX_EMPTY,
       MSG_HERO_CREST, MSG_RUZERIA, MSG_GLORY_CREST, MSG_PIRIKA, MSG_FERUZA,
       MSG_SILKARN, MSG_ENCHANT_SWORD, MSG_TOO_HOT, MSG_LION_KEY, MSG_COUNT };
/* 7C6E: start the 26-frame walk-in (face_left = enter from the right) */
void game_run_walk_in(Game *g);            /* play out a started walk-in now (a door into a town) */
void game_start_walk_in(Game *g, int face_left);

/* ---------------------------------------------- ring geometry (#126 steps 3, 4)
 * E = ring_extra(g) = Game.wide, 0 unless the wide view (or a debug run) asks
 * for more, so each helper is the original's constant by default.  Edges are counted from the
 * right on the live stride: edge_hi(g, 1) = 0x23 (the last column), 2 = 0x22,
 * 3 = 0x21, 4 = 0x20.  The left edges (1, 2, 3) do not move.  Ring deltas are
 * ring_delta(g, dr, dc), so a column -1 still lands in the previous row as the
 * original's pointers do. */
static inline int ring_extra(const Game *g) { return g->wide; }
static inline int ring_w(const Game *g)      { return RING_W_OF(ring_extra(g)); }
static inline int ring_size(const Game *g)   { return ring_w(g) * RING_H; }
static inline int ring_last(const Game *g)   { return ring_w(g) - 1; }
static inline int edge_hi(const Game *g, int k) { return ring_w(g) - k; }
static inline int view_cols(const Game *g)   { return VIEW_COLS_OF(ring_extra(g)); }
static inline int hero_col(const Game *g)    { return HERO_COL_OF(ring_extra(g)); }
static inline int hero_rcol(const Game *g)   { return HERO_RCOL_OF(ring_extra(g)); }
static inline int ring_delta(const Game *g, int dr, int dc) { return dr * ring_w(g) + dc; }
/* The rows the sim treats as "on screen" (#126 step 5).  The original's are the window's 18 (rows 0..0x11 from
 * scroll_row: the spawn band's row test, the shots' row kill, the 315C cell animation).  A wide ring's view is the
 * zoom-out 2 picture, which shows WIDE_VIEW_RT rows above the window and WIDE_VIEW_RB below it (render_zoom_view),
 * so with E > 0 those rows count too: nothing respawns in them and water animates in them, whatever zoom level is
 * on (the zoom level never changes the simulation). */
#define WIDE_VIEW_RT 5
#define WIDE_VIEW_RB 5
static inline int view_row0(const Game *g)   { return ring_extra(g) ? -WIDE_VIEW_RT : 0; }
static inline int view_rows(const Game *g)   { return 0x12 + (ring_extra(g) ? WIDE_VIEW_RT + WIDE_VIEW_RB : 0); }

/* The byte a ring read at an unwrapped index sees.  game_ring_index() is not
 * wrapped (6D6E), so a shot in ring row 63 past the last column reads past the
 * live ring: in the original E000 + 0x900.. is the E900 screen shadow, in the
 * port it has always been the Game fields that follow the 2304-byte ring[]
 * (the four render fields, then bg_ring[]).  That stays so for every E: an
 * index past ring_size(g) reads the same struct bytes after the ring storage,
 * the `ring tail`, whatever the storage's size -- so E = 0 sees exactly the
 * bytes it saw when the storage was 2304 bytes (§8.3).  The furthest such read
 * is 255 - ring_w bytes in (a uint8_t column), well inside the struct. */
_Static_assert(offsetof(Game, hero_drawn_ok) == offsetof(Game, ring) + RING_CAP &&
               offsetof(Game, bg_ring) - offsetof(Game, hero_drawn_ok) == 24 &&
               sizeof(uint8_t[RING_CAP]) % 4 == 0,
               "#126: the bytes after ring[] (the ring tail) are the ones the 2304-byte ring had");
static inline uint8_t ring_peek(const Game *g, int p)
{
    int n = ring_size(g);
    if (p < n) return g->ring[p];
    return ((const uint8_t *)g)[offsetof(Game, ring) + RING_CAP + (size_t)(p - n)];
}
/* the E this map runs with: the request clamped to what the map's width takes
 * (WIDE_E_FOR_W: MP84 at 64 columns takes 11, MP62 at 73 takes 16), or 0 in a
 * boss map / boss room (§2.9, §7 risk 4, §8.4) */
int  game_wide_for_map(const Game *g, const Map *m);
/* re-lay the live cavern state out for a ring of E = e, the hero on the same map cell (physics.c, §8.5) */
void game_relayout(Game *g, int e);
/* apply the request to the map the hero is on at once (a state load, W mid-cavern): 1 when the ring changed */
int  game_wide_sync(Game *g);

#endif
