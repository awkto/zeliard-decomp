/* test_physics.c — frame-by-frame assertions against docs/FIGHT.md §4-§5 on
 * synthetic maps (plus two checks on the real MP10 when the game files exist). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "map.h"
#include "gfx.h"
#include "physics.h"
#include "enemy.h"

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; fprintf(stderr, "  FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)

static Map tmap;
static Tileset ttiles;
static unsigned presented;
static void present(Game *g) { presented++; }

/* synthetic tileset: passable {0,1,2,8}, conveyor L = 0xB, R = 0xC, hazard = 0xD */
static void test_tiles(void)
{
    memset(&ttiles, 0, sizeof ttiles);
    static const uint8_t pass[24] = {0, 1, 2, 8, 0x0B, 0x0C};
    memcpy(ttiles.lists, pass, 24);
    ttiles.lists[0x18] = 0x0B; ttiles.lists[0x1C] = 0x0C; ttiles.lists[0x20] = 0x0D;
}

/* 96-wide map, thick ground from row 13 down */
static void flat_map(void)
{
    static char rows[MAP_ROWS][MAP_MAX_WIDTH + 1];
    static const char *ptr[MAP_ROWS];
    for (int r = 0; r < MAP_ROWS; r++) { memset(rows[r], r >= 13 ? '6' : '.', 96); rows[r][96] = 0; ptr[r] = rows[r]; }
    map_from_text(&tmap, 96, ptr);
}
static void set(int col, int row, int v) { tmap.grid[col][row] = (uint8_t)v; }

static Game G;
static void start(int col, int row, int face_left)
{
    game_init(&G, &tmap, &ttiles);
    G.present = present;
    game_place(&G, col, row, face_left);
    game_first_frame(&G);
}
static void step(uint8_t dirs) { G.dirs = dirs; game_step(&G); }
static int hcol(void) { return game_hero_map_col(&G); }
static int hrow(void) { return game_hero_map_row(&G); }

static void t_idle(void)
{
    flat_map(); start(30, 10, 0);
    for (int i = 0; i < 5; i++) { step(0); CHECK(hrow() == 10 && hcol() == 30 && G.vstate == V_GROUND, "idle hero moved: (%d,%d) v=%02x", hcol(), hrow(), G.vstate); }
    CHECK(G.hero_anim == 0x80, "idle pose expected");
}

static void t_walk(void)
{
    flat_map(); start(30, 10, 0);
    for (int i = 1; i <= 5; i++) { step(DIR_RIGHT); CHECK(hcol() == 30 + i, "walk right frame %d: col %d", i, hcol()); }
    CHECK(G.hero_scr_col == 12 && G.hero_scr_row == 10, "hero must stay on screen cell (12,10): (%d,%d)", G.hero_scr_col, G.hero_scr_row);
    CHECK(G.scroll_col == 35 - 16, "scroll_col %d", G.scroll_col);
    step(DIR_LEFT); CHECK(hcol() == 35 && (G.hero_flags & FACE_LEFT), "first Left turns without moving: col %d flags %02x", hcol(), G.hero_flags);
    step(DIR_LEFT); CHECK(hcol() == 34, "second Left moves: col %d", hcol());
    step(0); CHECK(G.hero_anim == 0x80, "release -> idle pose (the WALKING flag itself only clears on jump/down/block)");
    CHECK(G.hero_scr_col == 12 && G.hero_scr_row == 10, "camera");
}

static void t_wall(void)
{
    flat_map();
    for (int r = 10; r <= 12; r++) set(40, r, 6);        /* 3-high wall at col 40 */
    start(30, 10, 0);
    for (int i = 0; i < 15; i++) step(DIR_RIGHT);
    CHECK(hcol() == 38, "right column (col+2) stops before the wall: hero col %d (want 38)", hcol());
    /* from the other side, walking left: body/left column stops at 41 */
    start(50, 10, 1);
    for (int i = 0; i < 15; i++) step(DIR_LEFT);
    CHECK(hcol() == 40, "walking left the hero's own left column may overlap the wall (body stays adjacent): hero col %d (want 40)", hcol());
    /* a 1-high obstacle at head height blocks; crouch is not a way through while walking */
    flat_map(); set(40, 10, 6); start(30, 10, 0);
    for (int i = 0; i < 15; i++) step(DIR_RIGHT);
    CHECK(hcol() == 38, "head-row cell blocks walking: col %d", hcol());
    flat_map(); set(40, 12, 6); start(30, 10, 0);
    for (int i = 0; i < 15; i++) step(DIR_RIGHT);
    CHECK(hcol() == 38, "feet-row cell blocks walking: col %d", hcol());
    /* DCHR item cells (>= 0x49) are passable, gate cells 0x43 are solid to the body */
    flat_map(); set(40, 11, 0x49); start(30, 10, 0);
    for (int i = 0; i < 15; i++) step(DIR_RIGHT);
    CHECK(hcol() == 45, "item cell 0x49 is passable: col %d", hcol());
    flat_map(); set(40, 11, 0x43); start(30, 10, 0);
    for (int i = 0; i < 15; i++) step(DIR_RIGHT);
    CHECK(hcol() == 38, "gate cell 0x43 is solid to the body: col %d", hcol());
}

static void t_jump(void)
{
    flat_map(); start(30, 10, 0);
    /* hold Up: rows 10 -> 9 -> 8 -> 8 (stop) -> 9 -> 10 (land, crouch) */
    static const int want[] = {9, 8, 8, 9, 10, 10};
    static const uint8_t wv[] = {V_RISE, V_RISE, V_FALL, V_FALL, V_FALL, V_GROUND};
    for (int i = 0; i < 6; i++) {
        step(DIR_UP);
        CHECK(hrow() == want[i] && G.vstate == wv[i], "jump frame %d: row %d v=%02x (want %d %02x)", i + 1, hrow(), G.vstate, want[i], wv[i]);
    }
    CHECK(G.crouching == 0xFF, "landing after a 2-row fall crouches");
    CHECK(G.rise_rows == 0 && G.fall_rows == 0, "counters reset");
    CHECK(G.hero_scr_row == 10, "hero back on home row: %d", G.hero_scr_row);
    /* rise moves the hero on screen (row >= 7), not the world */
    start(30, 10, 0); step(DIR_UP);
    CHECK(G.hero_scr_row == 9 && G.scroll_row == 0, "rise moves the sprite up on screen: scr_row %d scroll_row %d", G.hero_scr_row, G.scroll_row);
    /* variable height: tap Up once -> 1 row up, 1 row down, no crouch */
    start(30, 10, 0);
    step(DIR_UP); CHECK(hrow() == 9 && G.vstate == V_RISE, "tap: rise 1");
    step(0);      CHECK(hrow() == 9 && G.vstate == V_FALL, "release ends the rise: row %d v=%02x", hrow(), G.vstate);
    step(0);      CHECK(hrow() == 10 && G.vstate == V_FALL, "fall 1 row: row %d v=%02x", hrow(), G.vstate);
    step(0);      CHECK(hrow() == 10 && G.vstate == V_GROUND && G.crouching == 0, "land without crouch: v=%02x crouch=%02x", G.vstate, G.crouching);
    /* crouch is released 2 frames after landing */
    start(30, 10, 0);
    for (int i = 0; i < 6; i++) step(DIR_UP);
    CHECK(G.crouching == 0xFF, "crouched on landing");
    step(0); CHECK(G.crouching == 0xFF, "still crouched after 1 frame");
    step(0); CHECK(G.crouching == 0, "crouch released after 2 frames");
    /* Feruza shoes: 4 rows */
    start(30, 10, 0); G.shoes = 1;
    int top = 10;
    for (int i = 0; i < 6; i++) { step(DIR_UP); if (hrow() < top) top = hrow(); }
    CHECK(top == 6, "Feruza shoes rise 4 rows: top row %d", top);
}

static void t_ceiling(void)
{
    flat_map();
    for (int c = 28; c <= 34; c++) set(c, 8, 6);        /* ceiling 2 rows above the head (head row 10 -> probe row 9 ok, row 8 solid) */
    start(30, 10, 0);
    step(DIR_UP); CHECK(hrow() == 9 && G.vstate == V_RISE, "first row under a 2-high gap: row %d", hrow());
    step(DIR_UP); CHECK(hrow() == 9 && G.vstate == V_FALL, "second row blocked by the ceiling: row %d v=%02x", hrow(), G.vstate);
    step(DIR_UP); CHECK(hrow() == 10, "falls back");
    flat_map();
    for (int c = 28; c <= 34; c++) set(c, 9, 6);        /* no headroom at all */
    start(30, 10, 0);
    step(DIR_UP); CHECK(hrow() == 10 && G.vstate == V_GROUND && G.hero_anim == 0x80, "no rise under a solid ceiling: row %d v=%02x", hrow(), G.vstate);
    /* only the centre column (col+1) is probed above the head */
    flat_map(); set(30, 9, 6); set(32, 9, 6); start(30, 10, 0);
    step(DIR_UP); CHECK(hrow() == 9, "side columns above the head do not block the jump: row %d", hrow());
}

static void t_diagonal_jump(void)
{
    flat_map(); start(30, 10, 0);
    step(DIR_UP | DIR_RIGHT); CHECK(hrow() == 9 && hcol() == 31, "diag frame 1: (%d,%d)", hcol(), hrow());
    step(DIR_UP | DIR_RIGHT); CHECK(hrow() == 8 && hcol() == 32, "diag frame 2: (%d,%d)", hcol(), hrow());
    step(DIR_UP | DIR_RIGHT); CHECK(hrow() == 8 && hcol() == 33 && G.vstate == V_FALL, "diag frame 3 (top, extra step): (%d,%d) v=%02x", hcol(), hrow(), G.vstate);
    step(DIR_UP | DIR_RIGHT); CHECK(hrow() == 9 && hcol() == 34, "air control keeps walking: (%d,%d)", hcol(), hrow());
    step(DIR_UP | DIR_RIGHT); CHECK(hrow() == 10 && hcol() == 35, "(%d,%d)", hcol(), hrow());
    step(0); CHECK(G.vstate == V_GROUND && hcol() == 35, "landed at %d", hcol());
}

static void t_gap(void)
{
    /* 1-cell gap: a walking hero crosses it, an idle hero drops in */
    flat_map();
    for (int r = 13; r < MAP_ROWS; r++) set(40, r, 0);
    start(34, 10, 0);
    for (int i = 0; i < 10; i++) { step(DIR_RIGHT); CHECK(hrow() == 10 && G.vstate == V_GROUND, "walking over a 1-cell gap: frame %d (%d,%d) v=%02x", i, hcol(), hrow(), G.vstate); }
    CHECK(hcol() == 44, "col %d", hcol());
    start(39, 10, 0);                                    /* body column 40 = over the hole, idle */
    step(0); CHECK(hrow() == 11 && G.vstate == V_FALL, "idle hero falls into a 1-cell hole: row %d v=%02x", hrow(), G.vstate);
    /* 2-cell gap: falls even while walking */
    flat_map();
    for (int r = 13; r < MAP_ROWS; r++) { set(40, r, 0); set(41, r, 0); }
    start(34, 10, 0);
    int fell_at = -1;
    for (int i = 0; i < 10; i++) { step(DIR_RIGHT); if (G.vstate == V_FALL && fell_at < 0) fell_at = hcol(); }
    CHECK(fell_at == 40, "2-cell gap: fall starts with the body over it + one extra step (69CB): first falling col %d (want 40)", fell_at);
    CHECK(hrow() > 10, "hero is falling: row %d", hrow());
}

static void t_edge_fall(void)
{
    flat_map();
    for (int c = 40; c < 96; c++) for (int r = 13; r < 17; r++) set(c, r, 0);   /* ground drops to row 17 after col 39 */
    start(34, 10, 0);
    /* walk right: at hero col 38 the body (39) is on the last floor cell; next step body 40 -> fall */
    int rows[12], cols[12];
    for (int i = 0; i < 12; i++) { step(DIR_RIGHT); rows[i] = hrow(); cols[i] = hcol(); }
    /* frames: 35,36,37,38,39 (body 40 over the void), then 1 row/frame + the single extra step of 69CB;
     * a walk-off clears WALKING, so holding Right in the air does not keep him moving (air control only
     * continues a jump that started while walking) */
    CHECK(rows[3] == 10 && cols[3] == 38, "frame 4: (%d,%d)", cols[3], rows[3]);
    CHECK(rows[4] == 10 && cols[4] == 39, "frame 5: body steps over the edge: (%d,%d)", cols[4], rows[4]);
    CHECK(rows[5] == 11 && cols[5] == 40, "walked off the edge: 1 row down + extra step: (%d,%d)", cols[5], rows[5]);
    CHECK(rows[6] == 12 && cols[6] == 40, "fall 1 row/frame, no acceleration: (%d,%d)", cols[6], rows[6]);
    CHECK(rows[7] == 13 && cols[7] == 40, "(%d,%d)", cols[7], rows[7]);
    CHECK(rows[8] == 14 && cols[8] == 40, "(%d,%d)", cols[8], rows[8]);
    CHECK(rows[9] == 14 && cols[9] == 40, "landed on row 14 (floor 17): (%d,%d)", cols[9], rows[9]);
    CHECK(G.crouching == 0xFF || G.crouch_release >= 1, "landing crouch after a 4-row fall (crouch %02x)", G.crouching);
    /* falling scrolls the world: the hero stays on his home row on screen */
    CHECK(G.hero_scr_row == 10 && G.scroll_row == 4, "world scrolled 4 rows: scr_row %d scroll_row %d", G.hero_scr_row, G.scroll_row);
    for (int i = 0; i < 6; i++) step(DIR_RIGHT);
    CHECK(hrow() == 14 && hcol() > 42 && G.vstate == V_GROUND, "walks on after landing: (%d,%d)", hcol(), hrow());
}

static void t_ladder(void)
{
    flat_map();
    for (int r = 4; r <= 12; r++) set(31, r, 1);        /* ladder in the hero's body column, rows 4..12 (floor 13 stays solid) */
    start(30, 10, 0);
    /* one row per rendered frame (each climbed row runs frame()); a step renders its own frame first,
     * then hero_input climbs until hero_anim is odd (65F9..661F): 1 row on mounting, then 2 per step */
    presented = 0; step(DIR_UP); CHECK(hrow() == 9 && G.on_ladder == 0xFF && presented == 2, "mount + climb 1 row: row %d ladder %02x frames %u", hrow(), G.on_ladder, presented);
    presented = 0; step(DIR_UP); CHECK(hrow() == 7 && presented == 3, "climb 2 rows in 2 frames: row %d frames %u", hrow(), presented);
    presented = 0; step(DIR_UP); CHECK(hrow() == 5 && presented == 3, "climb 2 rows in 2 frames: row %d frames %u", hrow(), presented);
    presented = 0; step(DIR_UP); CHECK(hrow() == 4 && presented == 2, "top reached: row %d frames %u", hrow(), presented);
    step(DIR_UP); CHECK(hrow() == 4, "top of the ladder: row %d", hrow());
    CHECK((G.scroll_row & 63) == ((4 - 10) & 63) && G.hero_scr_row == 10, "climbing scrolls the world (the [82] byte is not masked, 6621): scroll_row %d scr_row %d", G.scroll_row, G.hero_scr_row);
    /* descend: Down climbs back, 1 row per rendered frame */
    presented = 0; step(DIR_DOWN); CHECK(hrow() == 4 + (int)presented - 1 && presented >= 2, "descend: row %d frames %u", hrow(), presented);
    int r0 = hrow(); presented = 0; step(DIR_DOWN); CHECK(hrow() == r0 + (int)presented - 1 && presented >= 2, "descend: row %d frames %u", hrow(), presented);
    /* letting go: Down with no ladder below the feet -> drop */
    flat_map();
    for (int r = 4; r <= 9; r++) set(31, r, 1);          /* ladder ends at row 9 (floor at 13) */
    start(30, 10, 0);
    step(DIR_UP); step(DIR_UP); step(DIR_UP); step(DIR_UP);
    CHECK(hrow() == 4 && G.on_ladder == 0xFF, "at the top: row %d", hrow());
    step(DIR_DOWN); step(DIR_DOWN); step(DIR_DOWN); step(DIR_DOWN);
    CHECK(hrow() >= 7 && hrow() <= 10, "climbed down to the ladder end and let go: row %d", hrow());
    for (int i = 0; i < 6; i++) step(0);
    CHECK(hrow() == 10 && G.vstate == V_GROUND && G.on_ladder == 0, "back on the ground: row %d v=%02x ladder %02x", hrow(), G.vstate, G.on_ladder);
    /* falling onto a ladder grabs it (699D) */
    flat_map();
    for (int r = 6; r <= 13; r++) set(31, r, 1);
    for (int c = 0; c < 96; c++) for (int r = 13; r < 20; r++) if (c != 31) set(c, r, 0);   /* nothing but the ladder below row 13 */
    for (int c = 0; c < 96; c++) set(c, 20, 6);
    start(30, 10, 0);
    step(0); CHECK(G.on_ladder == 0xFF, "idle hero over a ladder cell grabs it while falling: ladder %02x row %d", G.on_ladder, hrow());
}

/* #154 Modern controls (G.modern_jump): JUMP is its own input and the stick's lone UP no longer jumps.
 * The engine side; with the switch off every other test here is the original's path. */
static void mstep(uint8_t dirs, int jump) { G.dirs = dirs; G.jump = (uint8_t)jump; game_step(&G); }
static void t_modern_jump(void)
{
    /* open ground: UP does nothing jump-like, JUMP jumps exactly as the original's UP */
    flat_map(); start(30, 10, 0); G.modern_jump = 1;
    for (int i = 0; i < 4; i++) { mstep(DIR_UP, 0); CHECK(hrow() == 10 && G.vstate == V_GROUND && G.rise_rows == 0, "modern: UP in the open does not jump (step %d): row %d v=%02x", i, hrow(), G.vstate); }
    mstep(DIR_UP | DIR_RIGHT, 0); CHECK(hrow() == 10 && hcol() == 31 && G.vstate == V_GROUND, "modern: UP+Right walks, no jump-walk: (%d,%d) v=%02x", hcol(), hrow(), G.vstate);
    flat_map(); start(30, 10, 0); G.modern_jump = 1;
    static const int want[] = {9, 8, 8, 9, 10, 10};
    for (int i = 0; i < 6; i++) { mstep(0, 1); CHECK(hrow() == want[i], "modern: JUMP held rises and falls as UP did (frame %d): row %d want %d", i + 1, hrow(), want[i]); }
    CHECK(G.crouching == 0xFF, "modern: the same landing crouch");
    flat_map(); start(30, 10, 0); G.modern_jump = 1;
    mstep(0, 1); CHECK(hrow() == 9 && G.vstate == V_RISE, "modern: a JUMP tap rises 1");
    mstep(DIR_UP, 0); CHECK(hrow() == 9 && G.vstate == V_FALL, "modern: the stick's UP does not carry the jump on: row %d v=%02x", hrow(), G.vstate);
    flat_map(); start(30, 10, 0); G.modern_jump = 1;
    mstep(DIR_RIGHT, 1); CHECK(hrow() == 9 && hcol() == 31 && G.diag_jump == 0xFF, "modern: JUMP + Right is the jump-walk: (%d,%d)", hcol(), hrow());
    /* UP+DOWN (the combo, SWIPE) keeps the original's meaning: no jump, no crouch */
    flat_map(); start(30, 10, 0); G.modern_jump = 1;
    mstep(DIR_UP | DIR_DOWN, 0); CHECK(hrow() == 10 && G.vstate == V_GROUND && !G.crouching, "modern: UP+DOWN neither jumps nor crouches: row %d crouch %02x", hrow(), G.crouching);
    /* a ladder: the stick's UP mounts and climbs exactly as before; JUMP does not climb */
    flat_map();
    for (int r = 4; r <= 12; r++) set(31, r, 1);
    start(30, 10, 0); G.modern_jump = 1;
    mstep(0, 1); CHECK(G.on_ladder == 0 && hrow() == 9 && G.vstate == V_RISE, "modern: JUMP at a ladder jumps, does not mount: row %d ladder %02x", hrow(), G.on_ladder);
    start(30, 10, 0); G.modern_jump = 1;
    mstep(DIR_UP, 0); CHECK(hrow() == 9 && G.on_ladder == 0xFF, "modern: UP mounts the ladder: row %d ladder %02x", hrow(), G.on_ladder);
    mstep(DIR_UP, 0); CHECK(hrow() == 7, "modern: UP climbs: row %d", hrow());
    mstep(DIR_DOWN, 0); CHECK(hrow() > 7, "modern: DOWN climbs down: row %d", hrow());
    /* ...the same climb with the switch off, for comparison */
    start(30, 10, 0);
    mstep(DIR_UP, 1); CHECK(hrow() == 9 && G.on_ladder == 0xFF, "classic: the jump field is ignored, UP mounts: row %d", hrow());
    /* switch off: JUMP alone does nothing, UP jumps (the original) */
    flat_map(); start(30, 10, 0);
    mstep(0, 1); CHECK(hrow() == 10 && G.vstate == V_GROUND, "classic: the jump field alone does nothing: row %d", hrow());
    mstep(DIR_UP, 0); CHECK(hrow() == 9 && G.vstate == V_RISE, "classic: UP jumps: row %d", hrow());
}

static void t_conveyor(void)
{
    flat_map();
    for (int c = 20; c < 60; c++) set(c, 12, 0x0C);     /* belt cells at feet height, pushing right */
    start(30, 10, 0);
    int c0 = hcol();
    for (int i = 0; i < 8; i++) step(0);
    CHECK(hcol() == c0 + 2, "belt pushes 1 cell every 4 frames: moved %d in 8 frames", hcol() - c0);
    CHECK(G.conveyor == 1, "conveyor flag 1 (right)");
    for (int i = 0; i < 4; i++) step(DIR_LEFT);          /* walking against the belt cancels the push */
    CHECK(hcol() == c0 + 2, "walking against the belt holds position: %d", hcol() - c0);
}

static void t_hazard(void)
{
    flat_map();
    for (int c = 30; c < 40; c++) set(c, 13, 0x0D);
    start(30, 10, 0);
    step(0); step(0);
    CHECK(G.on_hazard == 0xFF && G.hazard_frames >= 1, "hazard cell below the feet is detected every frame");
}

/* #60: currents (7699 lists 8028/802C) and the updraft (8024) push the hero
 * twice per frame and the frame then CARRIES ON (76C2 pops 76B8's return
 * address and the loop's push cx, so the handler returns to 6FAC).  The port
 * once read it as "frame aborted", and a hero pushed into a wall spun forever
 * without rendering a frame. */
static void t_current(void)
{
    uint8_t saved[0x30]; memcpy(saved, ttiles.lists, sizeof saved);
    ttiles.lists[6] = 0x09; ttiles.lists[7] = 0x0E;     /* passable */
    ttiles.lists[0x24] = 0x0E;                          /* updraft */
    ttiles.lists[0x28] = 0x09;                          /* current, pushes left */
    flat_map();
    for (int c = 20; c < 60; c++) for (int r = 10; r < 13; r++) set(c, r, 0x09);
    for (int r = 0; r < 13; r++) set(24, r, 6);         /* a wall on the left */
    start(40, 10, 0);                                   /* (game_first_frame already pushed once) */
    int c0 = hcol(); unsigned p0 = presented;
    step(0);
    CHECK(hcol() == c0 - 2 && presented == p0 + 1, "a current pushes 2 cells and the frame renders (moved %d, %u frames)", hcol() - c0, presented - p0);
    p0 = presented;
    for (int i = 0; i < 30; i++) step(0);
    CHECK(presented == p0 + 30, "pinned against a wall by a current: one rendered frame per step (%u in 30)", presented - p0);
    CHECK(hcol() == 24, "the current holds him at the wall (col %d, want 24 as in t_wall)", hcol());

    flat_map();
    for (int r = 4; r < 13; r++) set(31, r, 0x0E);      /* an updraft shaft under his centre column */
    start(30, 10, 0);
    int r0 = hrow(); p0 = presented;
    step(0);
    CHECK(hrow() == r0 - 2 && presented == p0 + 1, "an updraft lifts him 2 rows per rendered frame (76D4: 6621 twice): moved %d, %u frames", hrow() - r0, presented - p0);
    memcpy(ttiles.lists, saved, sizeof saved);
}

static const Door *taken;
static int door_cb(Game *g, const Door *d) { taken = d; return 0; }

static void t_mp10(const char *dir)
{
    static Map m; static Tileset t;
    if (map_load_system(&m, dir, 0)) { fprintf(stderr, "  (MP10 not available in %s: skipping the real-map checks)\n", dir); return; }
    if (gfx_load_tileset(&t, dir, m.tileset)) { fprintf(stderr, "  (tileset not available)\n"); return; }
    CHECK(m.width == 240 && m.cavern == 1 && m.row_bias == 10, "MP10 header: width %d cavern %d bias %d", m.width, m.cavern, m.row_bias);
    CHECK(t.lists[0] == 0 && t.lists[3] == 8 && t.lists[0x18] == 0x0B && t.lists[0x1C] == 0x0C && t.lists[0x20] == 0x0F, "MPP1 cell-0 lists");
    game_init(&G, &m, &t); G.present = present;
    game_place(&G, 61, 7, 0);
    G.nobj = 0;                 /* milestone (a) checks: no enemies (see test_combat.c) */
    CHECK(G.scroll_col == 45 && G.scroll_row == 61 && G.hero_scr_col == 12 && G.hero_scr_row == 10, "MURALLA door entry: scroll (%d,%d)", G.scroll_col, G.scroll_row);
    game_first_frame(&G);
    CHECK(game_ring_cell(&G, 12, 9) == DOOR_CELL, "door cell 0x4A above the hero after signs_draw: %02x", game_ring_cell(&G, 12, 9));
    for (int i = 0; i < 3; i++) { step(0); CHECK(hrow() == 7 && hcol() == 61 && G.vstate == V_GROUND, "stands in the door: (%d,%d)", hcol(), hrow()); }
    /* Up in the door: the C00A record (61,6) -> town MRMP col 205 */
    taken = NULL;
    G.on_door = door_cb;
    step(DIR_UP);
    CHECK(taken && taken->dest_map == 1 && taken->dest_row == 0xFF && taken->dest_col == 205, "door record found: %s", taken ? "yes" : "no");
    CHECK(hrow() == 7, "door press does not jump: row %d", hrow());
    /* walk right along the platform (row 10 is solid from col 48 to 80) */
    G.on_door = NULL;
    for (int i = 0; i < 15; i++) step(DIR_RIGHT);
    CHECK(hcol() == 76 && hrow() == 7, "walked 15 cells right on the MURALLA platform: (%d,%d)", hcol(), hrow());
    /* horizontal wrap: walk left across column 0 */
    game_place(&G, 3, 7, 1); G.nobj = 0; game_first_frame(&G);
    for (int i = 0; i < 6; i++) step(DIR_LEFT);
    CHECK(hcol() >= 230 || hrow() != 7 || G.vstate != V_GROUND || hcol() < 3, "wrapped/moved: col %d row %d", hcol(), hrow());
}


/* #154 on the real MP10: UP at a door enters it and does not jump, JUMP there jumps; UP on the elevator rides it */
static void t_modern_mp10(const char *dir)
{
    static Map m; static Tileset t;
    if (map_load_system(&m, dir, 0)) { fprintf(stderr, "  (MP10 not available: skipping)\n"); return; }
    if (gfx_load_tileset(&t, dir, m.tileset)) return;
    game_init(&G, &m, &t); G.present = present;
    game_place(&G, 61, 7, 0); G.nobj = 0; game_first_frame(&G);
    G.modern_jump = 1;
    taken = NULL; G.on_door = door_cb;
    mstep(DIR_UP, 0);
    CHECK(taken && taken->dest_row == 0xFF && taken->dest_col == 205, "modern: UP in the MURALLA door enters it: %s", taken ? "yes" : "no");
    CHECK(hrow() == 7, "modern: ...without a jump: row %d", hrow());
    game_init(&G, &m, &t); G.present = present;
    game_place(&G, 61, 7, 0); G.nobj = 0; game_first_frame(&G);
    G.modern_jump = 1; taken = NULL; G.on_door = door_cb;
    mstep(0, 1);
    CHECK(!taken && hrow() == 6 && G.vstate == V_RISE, "modern: JUMP in the door jumps and does not enter: %s row %d", taken ? "entered" : "no door", hrow());
    G.on_door = NULL;
    game_init(&G, &m, &t); G.present = present;
    game_place(&G, 48, 21, 0); G.nobj = 0; game_first_frame(&G);
    G.modern_jump = 1;
    int r0 = hrow();
    mstep(DIR_UP, 0); mstep(DIR_UP, 0);
    CHECK(hrow() == r0 - 2 && G.vstate == V_GROUND && G.fix[0].row == 22, "modern: UP rides the elevator: row %d -> %d, platform %d", r0, hrow(), G.fix[0].row);
}

/* ============================================ elevators / moving platforms */
/* docs/FIGHT.md §5 "Elevators" (7FDC/8074/818E) and the fixture-C patrol
 * (81AE/8244/8299).  MP10's own records are the fixtures under test. */
static void t_fixtures(const char *dir)
{
    static Map m; static Tileset t;
    if (map_load_system(&m, dir, 0)) { fprintf(stderr, "  (MP10 not available: skipping)\n"); return; }
    if (gfx_load_tileset(&t, dir, m.tileset)) return;
    /* the map's own lists: 2 elevators (A) and 4 patrolling platforms (C) */
    int na = 0, nb = 0, nc = 0;
    for (int i = 0; i < m.nfix; i++) { if (m.fix[i].kind == 0) na++; else if (m.fix[i].kind == 1) nb++; else nc++; }
    CHECK(na == 2 && nb == 0 && nc == 4, "MP10 fixtures: %d A, %d B, %d C", na, nb, nc);
    CHECK(m.fix[0].col == 48 && m.fix[0].row == 24 && m.fix[0].cell == 0x40, "elevator A0 at (48,24) cell 40");
    CHECK(m.fix[2].kind == 2 && m.fix[2].var == 1 && m.fix[2].state == 0x80 && m.fix[2].lim_l == 1 && m.fix[2].lim_r == 15,
          "platform C0: var %d state %02x limits %d..%d", m.fix[2].var, m.fix[2].state, m.fix[2].lim_l, m.fix[2].lim_r);

    /* 7FB1: the three DCHR cells are written into the ring every frame */
    game_init(&G, &m, &t); G.present = present;
    game_place(&G, 48, 21, 0); G.nobj = 0;
    game_first_frame(&G);
    CHECK(game_ring_cell(&G, 12, 13) == 0x40 && game_ring_cell(&G, 13, 13) == 0x41 &&
          game_ring_cell(&G, 14, 13) == 0x42, "the elevator's three cells are in the ring: %02x %02x %02x",
          game_ring_cell(&G, 12, 13), game_ring_cell(&G, 13, 13), game_ring_cell(&G, 14, 13));

    /* 8074: "up" raises the platform (and the hero) one row per frame; the
     * floor one row under it (row 25) is solid, so "down" is refused. */
    int r0 = hrow();
    step(DIR_UP); step(DIR_UP); step(DIR_UP);
    CHECK(hrow() == r0 - 3 && G.vstate == V_GROUND, "elevator up: row %d -> %d, vstate %02x", r0, hrow(), G.vstate);
    CHECK(G.fix[0].row == 21, "the platform record followed: row %d", G.fix[0].row);
    /* 7FDC: "down" brings it back */
    step(DIR_DOWN); step(DIR_DOWN);
    CHECK(hrow() == r0 - 1, "elevator down: row %d", hrow());
    CHECK(G.fix[0].row == 23, "the platform record followed down: row %d", G.fix[0].row);
    /* the floor blocks it at its home row */
    step(DIR_DOWN); step(DIR_DOWN); step(DIR_DOWN);
    CHECK(G.fix[0].row == 24, "the elevator stops on the floor at row %d", G.fix[0].row);

    /* 8074's own head-room test, which is *not* 8024's.  Going down (8024) the
     * platform wants the three cells one row below empty and the one cell down
     * and to the left free of sprites (`add si,0x23 / test [si],0x80`, then
     * `mov cx,3 / inc si / test [si],0xff`).  Going up (8074, which has its own
     * copy at 80AF) it wants the three cells one row above empty *and the three
     * cells two rows above free of sprites* (`sub si,0x24` twice, then
     * `80BA: test [si],0x80 / 80C0: test [bx],0xff`, three times).  The port
     * ran the down test in both directions, so a rising platform ignored a
     * sprite over its head and refused to move for one beside its feet. */
    for (int k = 0; k < 2; k++) {
        game_place(&G, 48, 21, 0); G.nobj = 0;
        game_first_frame(&G);
        int row0 = G.fix[0].row, rc = 48 - G.scroll_col;
        int p = k == 0 ? game_ring_index(&G, (uint8_t)((row0 - 2) & 0x3F), (uint8_t)rc)
                       : game_ring_index(&G, (uint8_t)((row0 - 1) & 0x3F), (uint8_t)(rc - 1));
        G.ring[p] = 0x80;                               /* a sprite marker */
        step(DIR_UP);
        if (k == 0)
            CHECK(G.fix[0].row == row0, "8074: a sprite two rows above holds the elevator down (row %d)",
                  G.fix[0].row);
        else
            CHECK(G.fix[0].row == row0 - 1, "8074: one beside the row above does not (row %d)",
                  G.fix[0].row);
    }

    /* 8244/8299: the fixture-C platform patrols at half speed and carries the
     * hero, reversing at lim_l with one paused frame. */
    game_place(&G, 8, 40, 0); G.nobj = 0;
    G.fixture_anim = 0;     /* [9F07] survives game_place (a door carries it); 79DC zeroes it */
    game_first_frame(&G);
    int prev = hcol(), moves = 0;
    for (int i = 0; i < 12; i++) { step(0); if (hcol() != prev) { moves++; prev = hcol(); } }
    CHECK(hcol() == 2, "carried left to the limit: col %d", hcol());
    CHECK(moves == 5, "var 1 moves every other frame: %d steps in 12 frames", moves);
    for (int i = 0; i < 12; i++) step(0);
    CHECK(hcol() > 2, "the platform reversed and carried the hero back right: col %d", hcol());

    /* 82B4: the carry window is exactly the ground window.  fight.bin compares
     * the platform's ring column against 0x21 minus the hero's, three times
     * (82E2/82EC), which with the camera holding [83] at 0x0C means "one of the
     * platform's three cells is the cell under his body column", ring column
     * [83]+5 -- the same cell 6D6E+0x6D tests for ground.  So the hero is
     * carried on the platform's leading cell and not one column past it: place
     * him where his support cell is the platform's *rightmost* cell and let it
     * run right, and he must ride, not walk off the front.  (The port used to
     * test `f->col <= hero <= f->col+2`, one column to the left, which pushed
     * him off the leading end of every rightward ride.) */
    {
        /* (a) his support cell is the platform's LEFTMOST cell: carried. */
        game_place(&G, 8, 40, 0); G.nobj = 0;
        game_first_frame(&G);
        Fixture *f = &G.fix[2];
        int c = hcol();
        f->state = 0; f->col = (uint16_t)(c + 1);        /* cells c+1..c+3, support = c+1 */
        f->drawn = 0;
        step(0); step(0);                                /* var 1: it moves every other frame */
        CHECK(G.vstate == V_GROUND && hcol() == c + 1,
              "82B4: carried off the platform's leftmost cell (col %d -> %d, vstate %02x)", c, hcol(), G.vstate);

        /* (b) one column further on, his support cell is past its rightmost:
         * not carried, and nothing may drag him along. */
        game_place(&G, 8, 40, 0); G.nobj = 0;
        game_first_frame(&G);
        f = &G.fix[2]; c = hcol();
        f->state = 0; f->col = (uint16_t)(c - 2);        /* cells c-2..c, support = c+1: off it */
        f->drawn = 0;
        step(0); step(0);
        CHECK(hcol() == c, "82B4: a platform whose cells stop short of his support cell does not "
                           "drag him (col %d -> %d)", c, hcol());
    }
}

/* ================================================ locked doors and keys */
/* docs/FIGHT.md §8 / 7E15: a locked door (letter bit7 clear) needs a key; the
 * key is spent, bit7 is set and the door's story flag is OR-ed with its mask. */
static void t_keys(const char *dir)
{
    static Map m; static Tileset t;
    if (map_load_system(&m, dir, 0)) return;
    if (gfx_load_tileset(&t, dir, m.tileset)) return;
    const Door *locked = NULL;
    for (int i = 0; i < m.ndoors; i++) if (!(m.doors[i].letter & 0x80)) { locked = &m.doors[i]; break; }
    CHECK(locked && locked->col == 26 && locked->row == 15, "MP10's locked door is (26,15)");
    if (!locked) return;
    CHECK(locked->flag_ptr == 3 && locked->flag_mask == 0x80, "its story flag is [03] bit7");

    game_init(&G, &m, &t); G.present = present;
    game_place(&G, 26, 16, 0); G.nobj = 0;
    G.on_door = door_cb; taken = NULL;
    game_first_frame(&G);
    G.keys = 0;
    step(DIR_UP);
    CHECK(!taken, "a locked door does not open without a key");
    CHECK(!strcmp(G.message, fight_message(MSG_DOOR_LOCKED)), "message: \"%s\"", G.message);
    CHECK(G.msg_box == 0xFF, "the message box is up");
    /* 7210: the box is erased 32 frames later */
    for (int i = 0; i < 32; i++) step(0);
    CHECK(G.msg_box == 0 && G.message[0] == 0, "the message box closes after 32 frames");

    G.keys = 2;
    G.door_msg_latch = 0;
    step(DIR_UP);
    CHECK(G.keys == 1, "one key spent, %u left", G.keys);
    CHECK(G.map->doors[0].letter & 0x80, "the door is now unlocked (letter %02x)", G.map->doors[0].letter);
    /* #110: 7E15 writes the byte into the map image at C00A, so a 6BFC
     * re-parse -- and a save state, which stores the raw image and re-parses it
     * on load -- keeps the door unlocked */
    {
        const uint8_t *raw = G.map->raw;
        size_t o = (size_t)((raw[0xA] | raw[0xB] << 8) - 0xC000);
        CHECK(o + 4 <= G.map->rawlen && (raw[o + 3] & 0x80),
              "the raw door record carries the unlocked bit");
        static Map mr;
        CHECK(map_parse(&mr, raw, G.map->rawlen) == 0 && (mr.doors[0].letter & 0x80),
              "a re-parse of the raw image keeps the door unlocked");
        map_free(&mr);
    }
    CHECK(G.page[3] & 0x80, "the door's story flag [03] bit7 was set");
    CHECK(G.sfx_request == 0x15 || sound_count(0x15) > 0, "sound 0x15 requested");
    step(DIR_UP);
    CHECK(taken && taken->dest_map == 1 && taken->dest_col == 27, "the unlocked door now opens");
}

/* ======================================================= the C00C patches */
/* 0x6BFC: {u16 flag_ptr, u8 mask, {u16 addr, u16 val}.. FFFF}.. FFFF */
static void t_patches(const char *dir)
{
    static Map m; static uint8_t page[256];
    if (map_load_system(&m, dir, 0)) return;
    CHECK(m.patches >= 0xC000, "MP10 has a C00C patch list at %04X", m.patches);
    memset(page, 0, sizeof page);
    CHECK(map_apply_patches(&m, page) == 0, "no patch fires with a fresh player page");
    /* every condition byte of the list must be a player-record address */
    int n = 0;
    for (int f = 0; f < 256; f++) {
        memset(page, 0, sizeof page);
        page[f] = 0xFF;
        static Map m2;
        if (map_load_system(&m2, dir, 0)) break;
        n += map_apply_patches(&m2, page);
        map_free(&m2);
    }
    CHECK(n > 0, "some story flag does fire MP10's patches (%d pokes)", n);
    map_free(&m);
}

/* ====================================================== the 26-frame walk-in */
/* 0x7C6E: after a transition the hero walks in over 26 frames, 8 px each. */
static void t_walk_in(const char *dir)
{
    static Map m; static Tileset t;
    if (map_load_system(&m, dir, 0)) return;
    if (gfx_load_tileset(&t, dir, m.tileset)) return;
    game_init(&G, &m, &t); G.present = present;
    game_place(&G, 61, 7, 0);
    G.nobj = 0;
    game_start_walk_in(&G, 0);
    CHECK(G.walk_in == 26 && G.walk_in_x == 40 && G.walk_in_dir == 8, "walk-in: %d frames from x=%d", G.walk_in, G.walk_in_x);
    CHECK(G.hero_entering == 0xFF, "hero_entering is set during the walk-in");
    for (int i = 0; i < 25; i++) step(0);
    CHECK(G.walk_in == 1 && G.walk_in_x == 40 + 25 * 8, "after 25 frames x = %d", G.walk_in_x);
    step(0);
    CHECK(G.walk_in == 0 && !G.hero_entering, "the walk-in ends after 26 frames");
    CHECK(G.hero_scr_col == 0x0C && G.hero_scr_row == m.row_bias && G.hero_anim == 0x80,
          "7D28: hero back on screen column 12, row %d", G.hero_scr_row);
    game_start_walk_in(&G, 1);
    CHECK(G.walk_in_x == 256 && G.walk_in_dir == -8 && (G.hero_flags & FACE_LEFT), "entering from the right");
}

/* cells 78DD's door arches cover, which are painted over the tile stream */
static int under_arch(const Map *m, int col, int row)
{
    for (int i = 0; i < m->ndoors; i++) {
        int dc = (int)m->doors[i].col, dr = m->doors[i].row;
        int d = col - dc; if (d < -(int)m->width / 2) d += m->width; if (d > (int)m->width / 2) d -= m->width;
        if (d >= -2 && d <= 4 && row >= dr - 1 && row <= dr + 4) return 1;
    }
    return 0;
}
static int ring_mismatch(const Game *g, const Map *m)
{
    int bad = 0;
    for (int c = 0; c < ring_w(g); c++) {
        int mc = (g->scroll_col + c) % m->width;
        for (int r = 0; r < MAP_ROWS; r++) {
            if (under_arch(m, mc, r)) continue;
            if (g->ring[r * ring_w(g) + c] >= 0x40) continue;   /* DCHR: arch / fixture */
            if (g->ring[r * ring_w(g) + c] != m->grid[mc][r]) { bad++; break; }
        }
    }
    return bad;
}

/* 68A0/66F8: the ring window must stay aligned with [80] however far the hero
 * has scrolled.  68A0 bumps [80] *before* it fetches the column it writes into
 * ring column 0x23; doing it the other way round leaves the ring one map column
 * to the left of what [80] says, and because every later scroll shifts that
 * column inwards the error spreads across the whole ring -- the hero's own
 * collisions then read the cell west of the one he is standing in, which is
 * what hid MP10's route from the navigator. */
static void t_scroll_ring(const char *dir)
{
    Map m; Tileset t;
    memset(&m, 0, sizeof m); memset(&t, 0, sizeof t);
    if (map_load_system(&m, dir, 0) || gfx_load_tileset(&t, dir, m.tileset)) {
        fprintf(stderr, "  (skipped: no game files in %s)\n", dir);
        return;
    }
    game_init(&G, &m, &t);
    G.present = NULL;
    game_place(&G, 61, 7, 0);
    G.nobj = 0;                       /* enemies write markers into the ring */
    game_first_frame(&G);
    /* walk east along the entrance shelf; after every step the 36 columns of
     * the ring must be map columns scroll_col .. scroll_col+35, except where
     * 78DD has painted a door arch over them */
    int bad_r = 0, bad_l = 0, steps = 0;
    for (int i = 0; i < 40; i++) {
        step(DIR_RIGHT);
        if (G.vstate != V_GROUND) break;
        steps++;
        bad_r += ring_mismatch(&G, &m);
    }
    CHECK(steps > 20, "the entrance shelf walk ran (%d steps east)", steps);
    CHECK(bad_r == 0, "after scrolling east the ring still matches [80] (%d bad columns)", bad_r);
    /* and the same walking back west, which uses 66F8 instead */
    for (int i = 0; i < 40; i++) {
        step(DIR_LEFT);
        if (G.vstate != V_GROUND) break;
        bad_l += ring_mismatch(&G, &m);
    }
    CHECK(bad_l == 0, "after scrolling west the ring still matches [80] (%d bad columns)", bad_l);
    /* and the cell the hero collides with is map column game_hero_map_col()+1
     * (66A5/684C test ring[tl] and ring[tl+2] around it) */
    int mism = 0;
    for (int i = 0; i < 20; i++) {
        step(DIR_RIGHT);
        int hc = (game_hero_map_col(&G) + 1) % m.width, hr = game_hero_map_row(&G);
        if (under_arch(&m, hc, hr)) continue;
        if (game_ring_cell(&G, G.hero_scr_col + 1, G.hero_scr_row) != m.grid[hc][hr]) mism++;
    }
    CHECK(mism == 0, "the hero's collision column reads the map cell it should (%d misses)", mism);
    map_free(&m);
}

/* ===================================================== #126 step 4: a wider ring
 * Game.wide = E columns more each side: a 36 + 2E stride, the hero pinned at
 * screen column 12 + E (ring column 17 + E), scroll_col placed so his map
 * column is the same as with E = 0.  game_wide_for_map is the per-map rule. */
static void t_wide_rule(const char *dir)
{
    static Map m;
    Game g; memset(&g, 0, sizeof g);
    memset(&m, 0, sizeof m);
    m.width = WIDE_MIN_MAP_W(WIDE_E_MAX); m.lvl_flags = 0;
    CHECK(game_wide_for_map(&g, &m) == 0, "no request, no extra columns");
    g.wide_req = WIDE_E_MAX;
    CHECK(game_wide_for_map(&g, &m) == WIDE_E_MAX, "E %d on a %d-wide map", WIDE_E_MAX, m.width);
    m.width--;
    CHECK(game_wide_for_map(&g, &m) == WIDE_E_MAX - 1, "a map one column too narrow for E %d (%d) takes E %d (#126 step 5: the clamp)", WIDE_E_MAX, m.width, WIDE_E_MAX - 1);
    m.width = 64;
    CHECK(game_wide_for_map(&g, &m) == 11, "MP84's 64 columns take E 11");
    m.width = WIDE_MIN_MAP_W(0);
    CHECK(game_wide_for_map(&g, &m) == 0 && WIDE_E_FOR_W(WIDE_MIN_MAP_W(1)) == 1 && WIDE_E_FOR_W(WIDE_MIN_MAP_W(1) - 1) == 0,
          "a %d-column map takes E 0", m.width);
    m.width = 240; g.wide_req = 200;
    CHECK(game_wide_for_map(&g, &m) == WIDE_E_MAX, "a request past the widest is the widest (%d)", game_wide_for_map(&g, &m));
    g.wide_req = 4; m.lvl_flags = 0x80;
    CHECK(game_wide_for_map(&g, &m) == 0, "a boss map (lvl_flags bit 7) keeps the original ring");
    m.lvl_flags = 0x40;
    CHECK(game_wide_for_map(&g, &m) == 0, "a boss room ([E6], lvl_flags bit 6) keeps the original ring");
    CHECK(RING_W_OF(WIDE_E_MAX) == 70 && RING_CAP == 70 * 64 && VIEW_COLS_OF(WIDE_E_MAX) == 62,
          "the widest ring's view is the 62 columns of the zoom-out 2 view (and 4 hidden columns each side)");
    /* every system map at E = 4 and at the widest: boss maps / rooms take 0, a map narrower than
     * WIDE_MIN_MAP_W(E) the largest E it takes (the list is docs/WIDESCREEN.md §8.3, §8.4) */
    int loaded = 0, bad = 0;
    for (int i = 0; i < 0x1F; i++) {
        static Map sm;
        if (map_load_system(&sm, dir, i)) continue;
        loaded++;
        for (int k = 0; k < 2; k++) {
            g.wide_req = k ? WIDE_E_MAX : 4;
            int want = g.wide_req;
            while (want > 0 && sm.width < WIDE_MIN_MAP_W(want)) want--;
            if (sm.lvl_flags & 0xC0) want = 0;
            int got = game_wide_for_map(&g, &sm);
            if (got != want) bad++;
            if (k && !(sm.lvl_flags & 0xC0) && got != WIDE_E_MAX)
                fprintf(stderr, "  (map %02X %s, %d columns: E %d)\n", i, sm.name, sm.width, got);
        }
        map_free(&sm);
    }
    if (!loaded) { fprintf(stderr, "  (no game files: skipping the per-map table)\n"); return; }
    CHECK(loaded == 0x1F && bad == 0, "the per-map rule over the %d system maps (%d wrong)", loaded, bad);
}

/* every ring cell is the map's: the corridor walk below has no enemies,
 * fixtures or doors, so nothing else writes into the ring */
static int ring_vs_map(const Game *g, const Map *m)
{
    int bad = 0;
    for (int c = 0; c < ring_w(g); c++) {
        int mc = (g->scroll_col + c) % m->width;
        for (int r = 0; r < RING_H; r++)
            if (g->ring[r * ring_w(g) + c] != m->grid[mc][r] || g->bg_ring[r * ring_w(g) + c] != m->grid[mc][r]) { bad++; break; }
    }
    return bad;
}

/* walk the first cavern end to end with a ring E columns wider each side: MP10
 * with a corridor carved through rows 4..9 and a floor at row 10, so the hero
 * walks all 240 columns (and over the seam) east and then back west.  After
 * every step the ring must be ring_fill's: map columns scroll_col ..
 * scroll_col + ring_w - 1, the hero's map column one further, his pin 12 + E. */
static void wide_walk(const char *dir, int e)
{
    static Map m; static Tileset t;
    memset(&m, 0, sizeof m); memset(&t, 0, sizeof t);
    if (map_load_system(&m, dir, 0) || gfx_load_tileset(&t, dir, m.tileset)) { fprintf(stderr, "  (skipped: no game files in %s)\n", dir); return; }
    uint8_t floor = m.grid[60][10];
    for (int c = 0; c < m.width; c++) { for (int r = 4; r <= 9; r++) m.grid[c][r] = 0; m.grid[c][10] = floor; }
    m.ndoors = 0;                       /* no arches painted over the ring (78DD) */
    game_init(&G, &m, &t);
    G.present = NULL;
    G.wide_req = (uint8_t)e;
    game_place(&G, 61, 7, 0);
    G.nobj = 0; G.nfix = 0;             /* no markers, no fixture cells */
    CHECK(G.wide == e && ring_w(&G) == 36 + 2 * e && hero_col(&G) == 12 + e && hero_rcol(&G) == 17 + e && view_cols(&G) == 28 + 2 * e,
          "E %d: the geometry (wide %d, stride %d, pin %d)", e, G.wide, ring_w(&G), hero_col(&G));
    CHECK(G.hero_scr_col == 12 + e && game_hero_map_col(&G) == 61 && G.scroll_col == (61 - (12 + e) - 4 + m.width) % m.width,
          "E %d: the entry places the same map column (scroll_col %d, pin %d, hero col %d)", e, G.scroll_col, G.hero_scr_col, game_hero_map_col(&G));
    CHECK(ring_vs_map(&G, &m) == 0, "E %d: the entry's ring is ring_fill's", e);
    game_first_frame(&G);
    int bad = 0, lost = 0, pin = 0, n = m.width + 12;
    for (int i = 1; i <= n; i++) {
        step(DIR_RIGHT);
        bad += ring_vs_map(&G, &m) ? 1 : 0;
        if (game_hero_map_col(&G) != (61 + i) % m.width || game_hero_map_row(&G) != 7 || G.vstate != V_GROUND) lost++;
        if (G.hero_scr_col != hero_col(&G)) pin++;
    }
    CHECK(bad == 0 && lost == 0 && pin == 0, "E %d: east %d columns, over the seam: ring = ring_fill at every step (%d bad steps, %d off the corridor, %d off the pin)", e, n, bad, lost, pin);
    bad = lost = pin = 0;
    step(DIR_LEFT);                     /* the turn (6A2A): he faces left first */
    bad += ring_vs_map(&G, &m) ? 1 : 0;
    int c0 = game_hero_map_col(&G);
    for (int i = 1; i <= n; i++) {
        step(DIR_LEFT);
        bad += ring_vs_map(&G, &m) ? 1 : 0;
        if (game_hero_map_col(&G) != (c0 - i + 2 * m.width) % m.width || game_hero_map_row(&G) != 7) lost++;
        if (G.hero_scr_col != hero_col(&G)) pin++;
    }
    CHECK(bad == 0 && lost == 0 && pin == 0, "E %d: and back west: ring = ring_fill at every step (%d bad steps, %d off the corridor, %d off the pin)", e, bad, lost, pin);
    /* a read past the live ring (a shot in row 63 beyond the last column) sees the ring tail: the
     * Game fields after ring[], as the 2304-byte ring had them, for every E */
    G.hero_drawn_ok = 0x5A;
    CHECK(ring_peek(&G, ring_size(&G)) == 0x5A && ring_peek(&G, ring_size(&G) - 1) == G.ring[ring_size(&G) - 1],
          "E %d: the ring tail starts right after the live ring", e);
    CHECK(ring_peek(&G, ring_size(&G) + 24) == G.bg_ring[0], "E %d: 24 bytes on, the tail is bg_ring[]", e);
    map_free(&m);
}
/* #126 step 5: doors and moving platforms at the edges of a wide ring.  MP10 with its records removed (no
 * sprite markers).  A door's 5x4 arch (78DD) is copied from E 0 with the arch well inside the ring; with the
 * widest ring it is placed so its column (`vc`, the ring column of door col + 3) is 2 and 4 (the left edge,
 * partly and fully in), and ring_w - 1, ring_w + 1, ring_w + 3 (the right edge): every arch cell that falls in
 * the ring is the template's, and nothing wraps into the other edge.  Then every C platform that moves is
 * placed at ring column 1 and ring_w - 4 and run 40 frames: it moves, its three cells are where its record is
 * whenever it is on the ring (82F8), and it leaves no copy of itself behind in its row (the 81BE erase at
 * the edges).  The same at E 0 is the control. */
static void t_wide_edges(const char *dir)
{
    static Map m; static Tileset t;
    memset(&m, 0, sizeof m); memset(&t, 0, sizeof t);
    if (map_load_system(&m, dir, 0) || gfx_load_tileset(&t, dir, m.tileset)) { fprintf(stderr, "  (skipped: no game files in %s)\n", dir); return; }
    m.nobj = 0;
    const int w = m.width;
    static const int ES[2] = { 0, WIDE_E_MAX };
    int doors_tested = 0;
    for (int di = 0; di < m.ndoors && doors_tested < 3; di++) {
        const Door *d = &m.doors[di];
        if (d->col < 45 || d->col > w - 45) continue;                    /* away from the map seam */
        doors_tested++;
        for (int k = 0; k < 2; k++) {
            const int e = ES[k];
            uint8_t T[4][5];
            game_init(&G, &m, &t); G.present = NULL; G.wide_req = (uint8_t)e;
            int V = 12;
            game_place(&G, (d->col + 3 - V + hero_col(&G) + 4 + w) % w, d->row, 0);
            game_signs_draw(&G);
            for (int r = 0; r < 4; r++) for (int c = 0; c < 5; c++) T[r][c] = G.ring[game_ring_index(&G, (uint8_t)((d->row + r) & 0x3F), (uint8_t)(V - 4 + c))];
            int bad = 0, wrap = 0, cells = 0;
            const int VS[5] = { 2, 4, ring_w(&G) - 1, ring_w(&G) + 1, ring_w(&G) + 3 };
            for (int j = 0; j < 5; j++) {
                V = VS[j];
                game_init(&G, &m, &t); G.present = NULL; G.wide_req = (uint8_t)e;
                game_place(&G, (d->col + 3 - V + hero_col(&G) + 4 + w) % w, d->row, 0);
                game_signs_draw(&G);
                for (int r = 0; r < 4; r++) {
                    const uint8_t row = (uint8_t)((d->row + r) & 0x3F);
                    for (int c = 0; c < 5; c++) {
                        int rc = V - 4 + c;
                        if (rc < 0 || rc >= ring_w(&G)) continue;
                        cells++;
                        if (G.ring[game_ring_index(&G, row, (uint8_t)rc)] != T[r][c]) bad++;
                    }
                    /* the far edge holds the map (ring_fill), not a wrapped piece of the arch */
                    int far = V < 8 ? ring_last(&G) : 0;
                    int mc = (G.scroll_col + far) % w;
                    if (G.ring[game_ring_index(&G, row, (uint8_t)far)] != m.grid[mc][row]) wrap++;
                }
            }
            CHECK(bad == 0 && wrap == 0 && cells == 4 * (3 + 5 + 5 + 3 + 1),
                  "E %d: door %d's arch at ring columns 2, 4, %d, %d, %d: every cell in the ring is the arch's (%d of %d wrong), none wraps (%d)",
                  e, di, ring_w(&G) - 1, ring_w(&G) + 1, ring_w(&G) + 3, bad, cells, wrap);
        }
    }
    CHECK(doors_tested > 0, "MP10 has doors to test (%d)", doors_tested);
    int plats = 0;
    for (int fi = 0; fi < m.nfix && plats < 3; fi++) {
        const Fixture *mf = &m.fix[fi];
        if (mf->kind != 2 || !mf->var || mf->col < 45 || mf->col > w - 45) continue;
        plats++;
        for (int k = 0; k < 2; k++) {
            const int e = ES[k];
            for (int side = 0; side < 2; side++) {
                game_init(&G, &m, &t); G.present = NULL; G.wide_req = (uint8_t)e;
                G.wide = (uint8_t)game_wide_for_map(&G, &m);                 /* the E game_place will give it, for ring_w below */
                const int want = side ? ring_w(&G) - 4 : 1;
                game_place(&G, (mf->col - want + hero_col(&G) + 4 + w) % w, mf->row, 0);
                G.nobj = 0;
                game_first_frame(&G);
                const Fixture *f = &G.fix[fi];
                const uint16_t c_start = f->col;
                int on = 0, bad = 0, ghost = 0, moved = 0;
                for (int n = 0; n < 40; n++) {
                    step(0);
                    if (f->col != c_start) moved = 1;
                    int rc = ((int)f->col - G.scroll_col + w) % w;
                    if (rc <= ring_w(&G) - 3) {
                        on++;
                        for (int q = 0; q < 3; q++) if (G.ring[game_ring_index(&G, f->row, (uint8_t)(rc + q))] != (uint8_t)(f->cell + q)) bad++;
                    }
                    for (int c = 0; c < ring_w(&G); c++) {
                        uint8_t v = G.ring[game_ring_index(&G, f->row, (uint8_t)c)];
                        if ((uint8_t)(v - f->cell) >= 3) continue;
                        if (rc <= ring_w(&G) - 3 && c >= rc && c < rc + 3) continue;
                        if (m.grid[(G.scroll_col + c) % w][f->row & 0x3F] == v) continue;
                        ghost++;
                    }
                }
                CHECK(moved && on > 0 && bad == 0 && ghost == 0,
                      "E %d: platform %d from ring column %d: moves (%d), on the ring %d frames with its cells in place (%d wrong), no copy left behind (%d)",
                      e, fi, want, moved, on, bad, ghost);
            }
        }
    }
    CHECK(plats > 0, "MP10 has moving platforms to test (%d)", plats);
    map_free(&m);
}
/* #126 step 5: the 315C cell animation covers what the wide ring's view shows.  Cavern 5's water (1B <-> 1C on
 * an odd [4FFF]) fills the whole ring; one pass changes exactly the original window's 28 x 18 cells at E 0
 * (ring cols 4..0x1F, rows 0..0x11 from scroll_row) and the zoom-out 2 picture's 62 x 28 at the widest (ring
 * cols 4..65, rows -5..22), wrapping at the ring's row 63. */
static void t_wide_anim(const char *dir)
{
    (void)dir;
    static Map m;
    memset(&m, 0, sizeof m); m.width = 200; m.cavern = 5;
    static const int ES[2] = { 0, WIDE_E_MAX };
    for (int k = 0; k < 2; k++) {
        memset(&G, 0, sizeof G);
        G.map = &m; G.wide = (uint8_t)ES[k]; G.scroll_row = 60; G.gf_frame = 0;   /* ++ makes it odd */
        memset(G.ring, 0x1B, sizeof G.ring);
        cell_anim(&G);
        int changed = 0, wrong = 0;
        for (int r = 0; r < RING_H; r++)
            for (int c = 0; c < ring_w(&G); c++) {
                int sr = (r - G.scroll_row) & 0x3F; if (sr > 40) sr -= 64;
                int want = c >= 4 && c < view_cols(&G) + 4 && sr >= view_row0(&G) && sr < view_row0(&G) + view_rows(&G);
                int got = G.ring[r * ring_w(&G) + c] == 0x1C;
                changed += got; if (got != want) wrong++;
            }
        int n = ES[k] ? 62 * 28 : 28 * 18;
        CHECK(changed == n && wrong == 0, "E %d: one water step changes the %d cells of the view (%d changed, %d wrong)", ES[k], n, changed, wrong);
    }
}

static void t_wide_walk0(const char *dir) { wide_walk(dir, 0); }
static void t_wide_walk4(const char *dir) { wide_walk(dir, 4); }
static void t_wide_walkmax(const char *dir) { wide_walk(dir, WIDE_E_MAX); }

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "../zeliard";
    test_tiles();
    struct { const char *name; void (*fn)(void); } tests[] = {
        {"idle", t_idle}, {"walk", t_walk}, {"walls", t_wall}, {"jump", t_jump}, {"ceiling", t_ceiling},
        {"diagonal jump", t_diagonal_jump}, {"gaps", t_gap}, {"edge fall", t_edge_fall}, {"ladder", t_ladder},
        {"conveyor", t_conveyor}, {"hazard", t_hazard}, {"currents", t_current}, {"modern jump", t_modern_jump},
    };
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        int before = fails;
        tests[i].fn();
        fprintf(stderr, "%-14s %s\n", tests[i].name, fails == before ? "ok" : "FAILED");
    }
    struct { const char *name; void (*fn)(const char *); } mtests[] = {
        {"mp10", t_mp10}, {"fixtures", t_fixtures}, {"keys", t_keys},
        {"patches", t_patches}, {"walk-in", t_walk_in}, {"scroll ring", t_scroll_ring},
        {"wide rule", t_wide_rule}, {"wide walk 0", t_wide_walk0}, {"wide walk 4", t_wide_walk4}, {"wide walk max", t_wide_walkmax}, {"wide edges", t_wide_edges}, {"wide anim", t_wide_anim}, {"modern mp10", t_modern_mp10},
    };
    for (size_t i = 0; i < sizeof mtests / sizeof mtests[0]; i++) {
        int before = fails;
        mtests[i].fn(dir);
        fprintf(stderr, "%-14s %s\n", mtests[i].name, fails == before ? "ok" : "FAILED");
    }
    fprintf(stderr, "%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
