/* smooth.h -- opt-in smooth scrolling (issue #127).  Presentation only; SDL-free.
 *
 * The game steps ~12 times a second and moves the hero, the scroll, enemies and
 * shots by whole 8 px cells, so the picture jumps.  Smooth mode keeps input
 * sampling and the step exactly where they are and shows the new state at once,
 * but draws it *displaced back to where the previous step had it* and slides it
 * to its true place over the step's interval:
 *
 *      offset(t) = (previous position - current position) * (1 - t)      t = 0..1
 *
 * t runs from the step to the next one's due time.  The first picture of a step
 * is the old position (so motion starts the moment the step happens, with no
 * latency over the unsmoothed game) and the last is the settled one.  This is
 * deliberately NOT previous->current interpolation of two states shown late: the
 * newest state is on screen from the first present, only its 8 px landing is
 * spread out.  A held key scrolls at constant speed because the slide is linear.
 *
 * What slides: the world (background tiles, from the scroll delta, wrapping at
 * the map seam and the 64-row ring), the hero (his own screen-cell delta, which
 * is nonzero where the camera does not follow him), and each enemy, shot and
 * spell sprite (its screen-cell delta since the previous step, matched by record
 * index), and each moving fixture (elevator, gate, platform: ring tiles that the map itself does not
 * hold) by its own screen-cell delta, so a lift carrying the hero stays under him while the rock
 * scrolls past.  An object with no usable history rides the world's slide, and a jump
 * of more than SMOOTH_MAX_PX is a teleport, not a slide, and is left alone.
 * The HUD and frame never move: only the playfield is redrawn.
 *
 * Offsets are whole framebuffer pixels, so they work through every filter and
 * zoom with no change to present.c (a 320x200 source pixel is the unit those
 * sample in anyway).  The engine's framebuffer is never involved: render.c only
 * honours the offsets while render_set_smooth() holds some. */
#ifndef ZEL_SMOOTH_H
#define ZEL_SMOOTH_H
#include "render.h"

#define SMOOTH_MAX_PX 24        /* a per-object move larger than this (3 cells) is a jump */

/* The modes T cycles through (#138, #161), the config's smooth=0..4 (old smooth=0/1 = off / camera):
 *   CAMERA  the slide described above, as #127/#131 built it: every offset (world, hero, enemies, shots,
 *           spells, fixtures) is spread over the one step it happened in, linearly.  An enemy that moves a
 *           cell every 4th step glides for one step and then stands for three.
 *   FULL    the same camera, and each enemy, shot and spell's own (world-relative) move is spread over that
 *           object's own pace: the steps since its previous move, up to SMOOTH_CADENCE_MAX, so one that steps
 *           a cell every 4th step glides on at a constant 2 px a step instead of hop-and-wait.  A move that
 *           comes while a glide is still under way starts from where the object is shown (no snap back); a
 *           spawn, a slot that changed identity, a jump of more than SMOOTH_MAX_PX or a camera jump snaps.
 *           The hero and the moving fixtures keep the per-step slide, so a lift or platform stays locked
 *           under the hero.  Objects are shown up to (pace - 1) / pace of a cell behind the sim (never ahead).
 *   SOFT    every offset of the CAMERA slide eases out over the first SMOOTH_SOFT_SPAN of the step and holds
 *           the rest: the world and the sprites land on the original's cells together, every step, so the
 *           original's step rhythm stays visible but nothing jumps 8 px between two pictures.
 *   HYBRID  (#161) the camera's slide, linear, for the world, the hero, the moving fixtures and the town's
 *           backdrop strips (a held key scrolls at a constant 1 px a refresh at speed 6 on 120 Hz), while each
 *           enemy, shot, spell and town NPC makes its OWN cell move (its offset less the world's) on SOFT's
 *           ease-out: enemies hop on the game's beat while riding a steady world.  Objects are matched as in
 *           SOFT; the hero follows the camera, so he stays locked to the scroll. */
enum { SMOOTH_OFF = 0, SMOOTH_CAMERA, SMOOTH_FULL, SMOOTH_SOFT, SMOOTH_HYBRID, SMOOTH_MODES };
#define SMOOTH_CADENCE_MAX 4    /* FULL: the longest pace (steps per move) a glide is spread over */
#define SMOOTH_SOFT_SPAN 0.6    /* SOFT: the share of the step the ease takes */
/* the OSD name of a mode ("OFF", "CAMERA", "FULL", "SOFT", "HYBRID"); anything else is "OFF" */
const char *smooth_mode_name(int mode);
/* the next mode T selects: off -> camera -> full -> soft -> hybrid -> off */
int  smooth_mode_next(int mode);
/* SOFT's progress curve: 0 at t <= 0, 1 at t >= SMOOTH_SOFT_SPAN, an ease-out (1 - (1 - u)^2) between */
double smooth_soft_curve(double t);

/* FULL: one object's own glide.  `g0` px is its offset (from where it is to where it is shown) at the step it
 * moved, spread over `k` steps; `j` steps of it have gone.  `since` counts the steps since its last move. */
typedef struct SmoothGlide { int16_t g0x, g0y; uint8_t k, j, since, live; } SmoothGlide;
/* one step of a glide: `hist` = the object was matched to the previous step's, (dx, dy) its own move in px
 * (where it was less where it is, world-relative).  Writes the own offset at the start and the end of this step. */
void smooth_glide_step(SmoothGlide *gl, int hist, int dx, int dy, int *sx, int *sy, int *ex, int *ey);
#define SMOOTH_ROW_REACH 16     /* rows above / below the window that still slide: the zoom-out views (#126) show 12 more each way */

typedef struct SmoothPos { int8_t ok; int8_t type; int16_t x, y; } SmoothPos;   /* screen cell */

typedef struct Smooth {
    int           have;                     /* prev holds a step */
    int           mode;                     /* SMOOTH_CAMERA / FULL / SOFT: what the last smooth_step_mode was given */
    const void   *map;
    int           scroll_col, scroll_row, hero_c, hero_r;
    SmoothPos     obj[MAX_OBJS], shot[MAX_SHOTS + 1], mag[4], fix[SMOOTH_FIXES];
    SmoothOfs     start;                    /* the offsets at t = 0 of the current step */
    SmoothOfs     end;                      /* ...and at t = 1 (all 0 but in FULL, where a glide can outlast the step) */
    SmoothGlide   gobj[MAX_OBJS], gshot[MAX_SHOTS + 1], gmag[4];   /* FULL: each object's own glide */
} Smooth;

/* wrapped signed difference a - b on a ring of n (n = 64 for rows, the map width for columns) */
int  smooth_wrap_delta(int a, int b, int n);
/* the part of a move of `px` pixels still to go at progress t (0 = just stepped, 1 = settled),
 * rounded to the nearest pixel, ties away from zero; t outside 0..1 is clamped */
int  smooth_remaining(int px, double t);
/* progress through a step that began `elapsed_ms` ago and lasts `period_ms` */
double smooth_progress(double elapsed_ms, double period_ms);
/* the ring column of a fixture's leftmost cell (physics.c 82F8), or -1 when it is not on the ring */
int  smooth_fixture_rcol(int col, int scroll_col, int map_width, int ring_w);   /* fixture_rcol (82F8) on a stride */
/* is a per-object move of (dx, dy) pixels a slide (else a jump)? */
int  smooth_is_slide(int dx, int dy);

/* Towns: the same slide for the town frame (town.c).  The tiles slide by the scroll_col delta,
 * the three backdrop strips by the back_steps delta times their own 4 / 8 / 16 px, the hero by
 * his screen-column delta and each NPC by its screen-cell delta, matched by record index.
 * Only whole-cell steps of one count slide; a door, a shop entry or a new map has no history. */
struct Town;
typedef struct SmoothTown {
    int       have;
    int       mode;                     /* as Smooth.mode */
    const void *map;                    /* the TownMap and its index: a new town forgets */
    int       index, scroll_col, back_steps, hero_c;
    int8_t    npc_ok[SMOOTH_NPCS], npc_type[SMOOTH_NPCS];
    int16_t   npc_x[SMOOTH_NPCS];       /* screen cell */
    SmoothOfs start, end;
    SmoothGlide gnpc[SMOOTH_NPCS];      /* FULL: each NPC's own glide */
} SmoothTown;
void smooth_town_step(SmoothTown *s, const struct Town *t);                 /* CAMERA */
void smooth_town_step_mode(SmoothTown *s, const struct Town *t, int mode);
void smooth_town_reset(SmoothTown *s);

/* the offsets `start` leaves at progress t (what smooth_at does for a cavern Smooth) */
void smooth_ofs_at(const SmoothOfs *start, double t, SmoothOfs *out);
/* the offsets of a step of mode `mode` at progress t: CAMERA is smooth_ofs_at, SOFT the same on
 * smooth_soft_curve(t), FULL runs each from `start` to `end` (which need not be 0), HYBRID is CAMERA for the
 * world, hero, fixtures and backdrop strips and, for each enemy / shot / spell / NPC, the world's part at t plus
 * its own part (its offset less wx / wy) at smooth_soft_curve(t) */
void smooth_eval(int mode, const SmoothOfs *start, const SmoothOfs *end, double t, SmoothOfs *out);

void smooth_reset(Smooth *s);               /* forget history: a map change, a menu, fast-forward */
/* Call once per game step, after the step: derives s->start from the previous step's
 * snapshot, then keeps this step as the next one's history. */
void smooth_step(Smooth *s, const Game *g);                         /* CAMERA */
void smooth_step_mode(Smooth *s, const Game *g, int mode);
/* this step's offsets at progress t, in the mode its smooth_step had (smooth_eval) */
void smooth_at(const Smooth *s, double t, SmoothOfs *out);
/* do two offset sets draw identically? */
int  smooth_same(const SmoothOfs *a, const SmoothOfs *b);

/* ---- vsync-locked pacing (#131; the web build, where the page's display frames are the clock) ----
 * A picture shown at display frame f is the one drawn in (or just before) frame f's requestAnimationFrame
 * callback.  A step that begins at frame f0 and is due at `deadline` (the game's own schedule, unchanged) is
 * really begun by the first frame whose time + eps reaches the deadline, so it lasts K whole frames, K known
 * in advance; the slide is then spread over exactly K frames, so the K-1 pictures after the first are spaced
 * evenly and the next step's first picture is the last position the slide was heading for.  No picture is
 * drawn twice in one frame and none is timed off the sleep timer. */
typedef struct SmoothVsync { double last, period, cand; int n, cn; } SmoothVsync;
void   smooth_vsync_init(SmoothVsync *v);                       /* assumes 60 Hz until measured */
/* a display frame began at `ts` ms: refines the period (frames the browser skipped count as several) */
void   smooth_vsync_update(SmoothVsync *v, double ts);
/* is a step due at the frame beginning at `ts`? (it begins by the first frame with ts + eps >= deadline) */
int    smooth_frame_due(double deadline, double ts, double eps);
/* how many frames from the one beginning at ts0 until the frame the deadline falls in (>= 1) */
int    smooth_frames_to(double deadline, double ts0, double period, double eps);
/* progress of a slide begun at frame ts0 and spread over `frames` frames, at the frame beginning at ts */
double smooth_frame_progress(double ts, double ts0, int frames, double period);


/* ---- display-locked pacing on the native builds (#161) ----
 * fclock.c gives the native builds a display frame clock (Android: AChoreographer; desktop: the vsync'd present, or a
 * timer grid at the display's period).  These are its pure, SDL-free parts. */
/* "Lock step to display": the refreshes a step of `step_ms` lasts when each one is a whole number of refreshes of
 * `refresh_ms` (round to nearest, at least 1).  Speed 6 (67.6 ms) on 120 Hz: 8; on 60 Hz: 4. */
int    smooth_lock_frames(double step_ms, double refresh_ms);
/* ...and the steps a second the game then runs at (1000 / (frames * refresh_ms)); 0 for a bad period */
double smooth_lock_rate(double step_ms, double refresh_ms);
/* A 32-bit `long` frame time (AChoreographer_postFrameCallback on a 32-bit ABI) back to 64 bits: the latest time
 * at or before `now_ns` whose low 32 bits are `low` (valid while the frame is under 4.29 s old) */
int64_t smooth_ts_unwrap32(int64_t now_ns, uint32_t low);
/* A frame grid: frame `no` began at `ts` ms, one every `period` ms.  The timer source of fclock.c and its tests. */
typedef struct SmoothGrid { double ts, period; uint32_t no; } SmoothGrid;
/* the newest frame begun at time t (never before g->no), and the time frame `no` begins */
uint32_t smooth_grid_frame_at(const SmoothGrid *g, double t);
double   smooth_grid_time_of(const SmoothGrid *g, uint32_t no);

/* ---- the wipe split (#161): split_step=2 ----
 * The DOSBox builds' bottom-first tear: the first picture of a step is the previous one with the new step's
 * picture below a row of the playfield; the whole new picture follows one refresh later.  The band's height
 * changes per step, pseudo-random but fixed by the step's number, 25..75 % of the playfield's `rows`. */
int smooth_wipe_rows(uint32_t step, int rows);
/* the split step's styles (the menu's Split step row, split_step= in the config) */
enum { SPLIT_OFF = 0, SPLIT_SPRITES, SPLIT_WIPE, SPLIT_MODES };

#endif
