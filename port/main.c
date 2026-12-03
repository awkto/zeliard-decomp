/* main.c — SDL2 shell (or headless PNG dumper) for the Zeliard port scaffold. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <time.h>
#include "sar.h"
#include "gfx.h"
#include "map.h"
#include "physics.h"
#include "render.h"
#include "video.h"
#include "png.h"
#include "enemy.h"
#include "boss.h"
#include "town.h"
#include "text.h"
#include "player.h"
#include "shop.h"
#include "status.h"
#include "shell.h"
#include "audio.h"
#include "cutscene.h"
#include "tear.h"
#include "trace.h"
#include "savestate.h"
#include "statekeys.h"
#include "playthrough.h"
#include "present.h"
#include "smooth.h"
#include "fclock.h"                     /* #161: the native builds' display frame clock */
#include "mapview.h"
#include "restore.h"
#include "speed.h"
#include "prompt.h"
#include "config.h"
#include "sync.h"
#include "synclife.h"
#include "syncdlg.h"
#include "autoatk.h"                   /* SDL-free (the pulse state lives in App) */
#ifdef HAVE_SDL
#include "input.h"
#endif
#include "touch.h"
#include "platform.h"
#include "menu.h"
/* #139: the in-game menu (Esc / Android Back / pad Start).  Every SDL build but the web
 * page, which keeps its HTML settings panel and the plain Esc pause. */
#if defined(HAVE_SDL) && !defined(__EMSCRIPTEN__)
#define ZEL_MENU 1
#include "menu_sdl.h"
#include "legend.h"                     /* #149: the legend's pages, shown as menu pages */
#include <sys/stat.h>                   /* the save slots' times */
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include <errno.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(d) _mkdir(d)
#else
#include <sys/stat.h>
#define MKDIR(d) mkdir((d), 0777)
#endif
#ifdef HAVE_SDL
#include <SDL.h>
#endif

#define FRAME_MS_DEFAULT 84.5           /* 20 ticks of 236.7 Hz at speed 5 */
#define TRACE_IDLE_MAX 2000             /* --trace: rendered frames allowed between two boundaries */

typedef struct {
    Shell    sh;                        /* the two-engine shell (shell.c) */
    uint8_t  fb[FB_W * FB_H];
    int      headless;
    unsigned shot_frame;
    unsigned max_frames;                /* --frames N: stop after N rendered frames */
    const char *shot_path;
    const char *script;                 /* headless key script */
    int      script_pos, script_left;
    uint8_t  script_dirs, script_btns;
    uint8_t  script_char;               /* 'C token: the key's ASCII, written to FF29 once */
    int      script_char_new;           /*   set when the token starts, cleared when applied */
    uint8_t  trace_char;                /* the FF29 key the current trace frame was played with */
    /* F7 "Restore Game" (#42 step 2b): restore.c owns the dialog; `restore_req`
     * (the key, or the F token) opens it at the next frame's present, as a
     * modal loop over the frozen frame; an accepted name is committed at the
     * true end of the frame (state_frame_done), like a loaded save state */
    Restore  rest;
    int      restore_req;
#define REST_Q_TAP 0x20000000           /* rest_q entry: a touch tap, (fy << 10) | fx in the 320x200 frame */
#define REST_Q_PI  0x10000000           /* rest_q entry, Modern UI (#152): a pad / touch input, | PI_* (prompt.h) */
    int      touch_prev_dirs, touch_prev_btn;   /* #54: edge detection for the dialogs */
    int      rest_q[16], rest_qn;       /* SDL keys the dialog has not consumed yet */
    int      sync_dlg;                  /* the ask-before-link dialog (#55) owns the keyboard */
    double   frame_ms;                  /* SPEED_FRAME_MS(speed): follows FF33 live (F9, --speed) */
    uint64_t   sp_b;                      /* #133: a shop's real-time clock: the performance counter at shop tick sp_n */
    unsigned sp_n;
    int      sp_rate;                   /* #148/#156: the rate sp_b/sp_n were taken at (the --fast-talk phase's times fast-forward's); 0 = none yet */
    int      fast_pic;                  /* #155: town_draw is drawing the fast printer's glyph (split_out defers it) */
    int      pic_pend;                  /* #155: a picture is in the texture, to go out once a display refresh has passed (frame_wait_to) */
    int      speed;                     /* FF33: 1 fastest .. 10 slowest, loader default 5 */
    SpeedDlg spd;                       /* F9 "Speed change" (#116) */
    int      speed_req;
    AutoAtk  atk;                       /* the A / S / Combo pulse state (autoatk.h) */
    int      scale;
    int      square;                /* --aspect 1:1: present the framebuffer unscaled in shape */
    int      filter;                /* --filter: a FILTER_* value (#53) */
    int      quit;
    int      verbose;
    int      dump_audio;
    /* the cutscenes (opdemo / enddemo).  `intro` = -1 auto (a plain interactive
     * launch), 0 never, 1 always; `intro_act` runs one act on its own. */
    int      intro, intro_act, ending, intro_only;
    int      video;                     /* --video: which of the five drivers renders */
    unsigned cs_frames;
    Cutscene cs;
    /* set by --fullscreen in the arg parser, which is compiled either way;
     * only the SDL window path reads it (a headless build has no window) */
    int      fullscreen;
    /* --trace DIR: the differential harness (docs/HARNESS.md, trace.c).  One
     * frames.jsonl line per frame boundary; the script advances only there. */
    const char *trace_dir;
    FILE    *trace_f;
    unsigned trace_n;                   /* the next trace frame number */
    unsigned walk_n;                    /* walk-in pictures written so far (#117) */
    unsigned dsv_n;                     /* dissolve pictures written so far (#118) */
    unsigned side_n;                    /* side pictures written so far (#119) */
    uint8_t  side_snap[FB_W * FB_H];    /* the screen SIDE_SNAP kept */
    unsigned png_every;                 /* --png-every K */
    unsigned rng_mark;                  /* g->rng_calls at the previous boundary */
    int      trace_done;                /* script exhausted: the run is stopping */
    unsigned trace_idle;                /* presents since the last boundary (shops, status) */
    /* --state-save-at N FILE / --state-load FILE: realtime save states (#52).
     * The save fires once, at trace frame boundary N, once that frame's
     * post-boundary tail has run (shell.frame_done); the load re-enters the
     * saved map/town and continues the trace numbering at N+1. */
    const char *state_save;             /* --state-save-at FILE (NULL = off) */
    unsigned  state_save_at;            /* --state-save-at N */
    int       state_save_done;
    int       state_save_pending;       /* boundary N seen; save when its frame ends */
    unsigned  state_save_rng;           /* g->rng_calls at boundary N (the trace delta base) */
    const char *state_load;             /* --state-load FILE (NULL = off) */
    /* #52 step 2: the player-facing save states.  `sk` owns the request queue,
     * the slot file names and the OSD text (port/statekeys.c); a key press or an
     * injected event queues a request and state_frame_done runs it at the true
     * end of the frame, which is the only resumable point. */
    StateKeys sk;
    const char *state_dir_opt;          /* --state-dir DIR (tests, headless) */
    int       sk_combo;                 /* a Ctrl/Alt save-load key fired: don't also attack/cast */
    /* --state-inject save:N[:slot] / load:N[:slot]: queue a request at trace
     * boundary N -- the headless equivalent of pressing the key, for the proof */
    struct { int kind; unsigned frame; int slot; } st_ev[8];
    int       n_st_ev;
    /* --pilot ROUTE: the autopilot (playthrough.c) answers the input at each
     * boundary instead of --script; --emit-script FILE writes what it fed,
     * run-length coded, as a --script that replays it exactly */
    Play    *pilot;
    int      pilot_state;               /* 0 flying, 1 route done (tail), -1 failed */
    unsigned pilot_tail;                /* --pilot-tail N: idle frames after the route */
    FILE    *emit_f;
    char     emit_tok[16];
    unsigned emit_n, emit_count;
#ifdef HAVE_SDL
    SDL_Window *win; SDL_Renderer *ren; SDL_Texture *tex;
    SDL_GameController *pad;            /* controller 0, opened on the fly */
    Input    in;                        /* #42: the key/button bindings, one table */
    Touch    touch;                     /* #54: the on-screen controls */
    int      paused;                    /* Esc: the original pauses, it does not quit */
    int      bg_paused;                 /* Android: paused by the app going to the background, so coming back resumes */
    int      bg_flush;                  /* Android: finish the frame so the queued background save runs, before SDL blocks us */
    int      esc_edge;                  /* Esc was pressed; what that means is the caller's */
    char     title_base[900];           /* the engine's own title, re-applied when pause flips */
    int      scene;                     /* what frame_wait is waiting inside: 0 other, 1 cavern (M opens the map), 2 town (M says no map) */
    int      mv_open;                   /* the M-key map viewer is up: frame_wait holds the game (mapview.h) */
    Game    *mv_g;                      /* the cavern it shows, valid while mv_open */
    SDL_Texture *mv_tex;                /* the map raster, built when it opens */
    int      mv_ox, mv_oy, mv_center;   /* view origin in cells; mv_center: re-centre on the hero at the next draw */
    Uint32   mv_note_until;             /* "No map in town" shows until this SDL tick */
    int      mv_cs;                     /* #142: the zoom, window pixels per cell (0 = the whole-map fit) */
    int      mv_touch;                  /* it was opened with the touch controls up: finger gestures, a close button */
    int      mv_bot;                    /* the footer's height as last drawn (the layout's bottom edge) */
    long long mv_fid[2]; int mv_fn;     /* the fingers on the map (one: drag, two: pinch) */
    int      mv_fx[2], mv_fy[2];
    int      mv_pd0, mv_pcs0;           /* the pinch's starting distance and cell size */
    int      mv_dax, mv_day;            /* drag pixels not yet a whole cell */
    int      mv_tap_x, mv_tap_y, mv_moved; Uint32 mv_tap_t, mv_last_tap;
    int      pf_zoom;                   /* ...and what the last present_frame did, for the viewer's redraw */
    int      pf_w, pf_h;                /* the last picture size present_frame drew, so the viewer can redraw under itself */
    Uint64   pres_pc;                   /* #143: when the last present began (SDL_GetPerformanceCounter) */
    double   disp_ms;                   /* #143: the display's refresh period, ms (60 Hz when SDL does not say) */
    int      split_now;                 /* ...this picture is to go out in two (set by the step for its next cavern_draw / town_draw) */
    int      split_pend;                /* ...the full picture is in a->tex and goes out one display refresh after the first */
#ifdef ZEL_MENU
    MenuUI   menu;                      /* #139: the in-game menu; up exactly while paused by Esc / Back / Start */
    MenuHost menu_host;
    Game    *menu_g;                    /* the game the menu acts on (save / load / map); NULL in a cutscene */
    Legend  *legend;                    /* #149: loaded from the game files the first time it is opened */
    int      legend_dirty;              /* ...rebuild its pages from the record before they are shown next */
#endif
#endif
    int      legend_hide;               /* #149: the legend hides what has not been reached (legend_hide=, on by default) */
    int      menu_layout;               /* --menu-layout: MENU_LAYOUT_MOBILE on Android, else desktop */
    int      touch_cfg;                 /* #139: the menu changed the touch settings: write them to zeliard.ini */
    int      haptics;                   /* #139: touch.haptics, a tick on every control press (Android) */
    int      landscape;                 /* #139: orientation=landscape (Android; portrait is the phone default) */
    unsigned touch_presses_seen;        /* touch.presses already ticked */
    int      audio_cur;                 /* the sound device this run uses (the menu shows it) */
    int      video_next, audio_next;    /* #139: a driver / sound device picked in the menu for the next start (-1 = unchanged) */
    int      zoom;                      /* Z: the zoom level (render.h ZOOM_*): 1 crops the decorative border (present.h); 2, 3 are the wide view's zoom-out levels (#126) */
    int      zoomable;                  /* the picture about to be presented has the stone frame (cavern, town, shops, status) */
    /* #127 smooth scrolling (opt-in, presentation only): sm is the step history, sm_ofs the offsets
     * on screen now, sm_live is set while the current step is still sliding and frame_wait should
     * keep presenting, sm_gap_ms the least time between two such presents (the display period) */
    int smooth, sm_live;
    int modern_ui;                      /* #152 Modern UI: no keyboard needed in play (the touch strip, the speed's - / +, #145) */
    int modern_ctl;                     /* #154 Modern controls: JUMP its own input (Game.modern_jump), the Xbox-style pad and touch layout */
    int in_town;                        /* #154: the last step was a town's (the touch JUMP reads OK there) */
    int any_press;                      /* #154: a touch or a pad button since the cutscene's last poll (any of them skips an act) */
    int last_dev;                       /* #152: the device last used (PD_*, -1 none yet): which hint the prompts show */
    uint8_t pad_dlg_dirs;               /* #152: the stick's directions at the last dialog poll (its edges are the moves) */
    uint8_t name_q[24]; int name_qn;    /* #152: FF29 bytes still to type into the sage's name box, one a poll */
    int sage_was;                       /* #152: shop_text_entry at the last town poll (its rise offers the default name) */
    int pic_x, pic_y, pic_w, pic_h;     /* #152: where the game picture went in the window (the hint line sits on it) */
    int split;                          /* #143 split step (presentation only): SPLIT_OFF / SPLIT_SPRITES (#143) / SPLIT_WIPE (#161), see split_out */
    int smooth_lock;                    /* #161 "Lock step to display": each step lasts a whole number of refreshes (lock_frames) */
    /* #161 the native display frame clock (fclock.h), while fc_active: the frame being drawn, its time, and whether a picture
     * has gone out in it yet; the lock's frames (the step's first and the one the wait ends in); a step's first frame */
    uint32_t fc_no, lk_step, lk_due, sm_f0;
    double fc_ts;
    int fc_fresh, lk_armed;
    uint64_t fc_miss_pc;
    int fix_feather;                    /* #150 (opt-in, gameplay): the Kioku Feather goes to the furthest sage met, see game_feather_map */
    int fast_talk;                      /* #148 (opt-in, pacing only): shop text at once, shop waits and dissolves faster, see fast_phase */
    /* #126 the wide (16:10) cavern view, opt-in, presentation only: `wide` is the setting (W), wfb the
     * 384x200 (up to 592x280 at the zoom-out levels) screen it is composed in (render_frame_view + the HUD
     * band of fb), tex_w/tex_h the size of `tex`, which follows the picture (320x200 for everything but a
     * plain wide cavern frame) */
    int wide, wide_dirty;
    int ring_dbg;                       /* ZEL_RING_EXTRA (debug, #126 step 4), -1 when not set: overrides the E wide mode asks for */
    int tex_w, tex_h;
    uint8_t wfb[RENDER_WIDE_MAX_W * RENDER_WIDE_MAX_H];
    Smooth sm;
    SmoothTown tsm;                     /* the town frame's history (scene 2) */
    SmoothOfs sm_ofs;
    uint64_t sm_last_pc;
    double sm_gap_ms;
    unsigned sm_presents;               /* extra (between-step) presents, for the web measurement */
    int smlog;                          /* --smooth-log: one stderr line per present / step (#131 measurement) */
    unsigned sm_step_no;
    uint64_t sm_log_t0;
    int sm_woke;                        /* web: what ended the last smooth wait: 1 requestAnimationFrame, 2 the timer */
    SmoothVsync vs;                     /* web: the display frames' period, from the page's requestAnimationFrame times */
    double sm_ts0, sm_drawn_ts;         /* the display frame the step's first picture went out with / the last picture's */
    int sm_frames;                      /* display frames the step lasts (0 = not worked out yet) */
    int turbo, turbo_n, force_draw, clock_reset;     /* host fast-forward (hold ACT_TURBO): shorter frame wait, most presents skipped, music and effects ticked TURBO_MULT times faster */
    int live_script;                    /* ZEL_LIVE_SCRIPT (test hook, #138): a->script feeds a windowed cavern run */
    int yield_test;                     /* web only: --yield-test yields to the browser at every present, even headless (ASYNCIFY coverage under node) */
} App;

/* --yield-test (web only): yield to the browser at every present, even headless,
 * so tools/web/run_scenarios.sh exercises the ASYNCIFY paths under node */
#ifdef __EMSCRIPTEN__
#define YIELD_TEST(a) do { if ((a)->yield_test) emscripten_sleep(0); } while (0)
#else
#define YIELD_TEST(a) do { (void)(a); } while (0)
#endif

/* STICK's F1 / F2 hotkeys (docs/SERVICES.md 01E3).  Kept outside the SDL block
 * because the config remembers them (#42): the exit path reads them whichever
 * build this is. */
static int music_on = 1, sfx_on = 1;

/* Web build: a browser tab is never "exited", so the exit-time zeliard.ini write
 * (config_capture below) never happens.  The page's settings menu reads that file
 * on the next visit, so write it as soon as a setting changes.  Native keeps
 * writing on exit only. */
#ifdef __EMSCRIPTEN__
static Config *g_prefs_cfg; static int g_prefs_backend;
static void prefs_save(const App *a);
#define PREFS_CHANGED(a) prefs_save(a)
#else
#define PREFS_CHANGED(a) ((void)(a))
#endif

/* #126 step 5: the ring extra the wide simulation asks for (comment above its old place, W toggle) */
static int wide_sim_e(const App *a)
{
    if (a->ring_dbg >= 0) return a->ring_dbg;
    return (a->wide && a->video == VID_MCGA && !a->headless && !a->trace_f) ? WIDE_E_MAX : 0;
}

#ifdef HAVE_SDL
static int f1_was, f2_was;

static void dump_png(App *a, Game *g);
static void title_apply(App *a);

/* ------------------------------------------------------------ the shell */
/* The cavern and the town each ran their own copy of this; they now share it,
 * so a feature added here reaches both.  Nothing below touches the engine --
 * `make test` and `make verify` never enter this file. */

/* Fast-forward.  A host feature: the engine runs exactly the same frames, they
 * just come round TURBO_MULT times as fast and only one in TURBO_SHOW is drawn
 * (the engine never sees either).  Never active headless, so traces and
 * scenarios cannot differ.  Audio is muted for the hold: the synth is driven in
 * real time by the device callback, not by game frames, so at 6x the music and
 * effects would only trail behind the action. */
#define TURBO_MULT 6
#define TURBO_SHOW 3
/* #156 test hook: ZEL_LAT_LOG=FILE writes one line per key edge (K), engine step (S: the input it read), present (P:
 * F a new picture, H a held one, with how long SDL_RenderPresent blocked) and fast-forward change (T), each with the
 * ms since start, so a script can measure key -> picture latency and the step cadence around a fast-forward hold. */
static FILE *lat_f;
static int lat_held;                    /* present_hold is presenting */
static double lat_t0;
static double lat_now(void) { return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency(); }
static void lat_log(const char *fmt, ...)
{
    if (!lat_f) return;
    if (lat_t0 == 0) lat_t0 = lat_now();
    va_list ap;
    va_start(ap, fmt);
    fprintf(lat_f, "%.3f ", lat_now() - lat_t0);
    vfprintf(lat_f, fmt, ap);
    va_end(ap);
    fputc('\n', lat_f);
}

static void turbo_poll(App *a)
{
    int on = 0;
    if (!a->headless && !a->paused) {
        const Uint8 *k = SDL_GetKeyboardState(NULL);
        on = input_key_down(&a->in, ACT_TURBO, 0, k, 0) || input_pad_down(&a->in, ACT_TURBO, a->pad)
          || touch_turbo_held(&a->touch);
    }
    if (on != a->turbo) { a->turbo = on; a->turbo_n = 0; a->clock_reset = 1; audio_set_turbo(on ? TURBO_MULT : 1); lat_log("T %d", on); }
}
/* true when this frame's picture is not to be drawn */
static int turbo_skip(App *a)
{
    if (a->force_draw) { a->force_draw = 0; return 0; }   /* the caller already decided to draw this one */
    return a->turbo && (++a->turbo_n % TURBO_SHOW) != 0;
}
static double frame_period_ms(const App *a, double ms) { return a->turbo ? ms / TURBO_MULT : ms; }

#ifdef __EMSCRIPTEN__
/* Web: the PAGE owns fullscreen (packaging/web/keys.js requests it on the stage element, in the key
 * event so the browser grants it).  SDL's own Emscripten fullscreen resizes the canvas to the screen
 * and restores a stale size and CSS when the browser (Esc) leaves it, which left the game cut off.
 * The SDL window never goes fullscreen; the page fits the canvas to the stage (the backing size
 * follows, #137 below) and present.c letterboxes inside it.  Module.zelFs is the DOM's state (-1 until the first change). */
EM_JS(int, web_fs_state, (void), { return Module.zelFs === undefined ? -1 : Module.zelFs; });
EM_JS(void, web_fs_toggle, (void), { if (Module.zelToggleFullscreen) Module.zelToggleFullscreen(); });
/* #137: the canvas backing store is the canvas's displayed size (its CSS size x devicePixelRatio, which the
 * page's fit() publishes as Module.zelBack), not the window size --scale gives.  present.c draws the scanline
 * and grille masks at the output size; a backing store the browser then resamples to the screen (pixelated)
 * bands them unevenly, worst in the wide zoom-out 2 view (280 lines in a 720-px canvas, under the 3 px a line
 * the masks need).  So the port only publishes the picture's shape (Module.zelAspect, which fit() sizes the
 * canvas by, never from the canvas's own width / height) and takes the backing size the page asks for. */
EM_JS(void, web_view_aspect, (double r), { Module.zelAspect = r; if (Module.zelFit) Module.zelFit(); });
EM_JS(int, web_backing_w, (void), { return Module.zelBack ? Module.zelBack[0] | 0 : 0; });
EM_JS(int, web_backing_h, (void), { return Module.zelBack ? Module.zelBack[1] | 0 : 0; });
#endif
static void toggle_fullscreen(App *a)
{
#ifdef __EMSCRIPTEN__
    web_fs_toggle();            /* only a rebound key lands here; the default keys are the page's */
    return;
#endif
    a->fullscreen = !a->fullscreen;
    if (SDL_SetWindowFullscreen(a->win, a->fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0)
        fprintf(stderr, "[video] fullscreen: %s\n", SDL_GetError());
    else if (a->verbose)
        fprintf(stderr, "[video] %s\n", a->fullscreen ? "fullscreen" : "windowed");
    PREFS_CHANGED(a);
}

/* #52 step 2: the save/load confirmation, drawn over the picture in the
 * presentation layer only.  The engine framebuffer is never touched, so
 * `make verify` and the traces cannot see it. */
static void turbo_draw(App *a, int ow, int s)
{
    /* two chevrons, top right: the fast-forward mark */
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    int cw = 4 * s, gap = 2 * s, x0 = ow - 4 * s - 2 * (cw + gap), y0 = 3 * s;
    SDL_Rect bar = { x0 - 2 * s, y0 - 2 * s, 2 * (cw + gap) + 2 * s, 7 * s + 4 * s };
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 190);
    SDL_RenderFillRect(a->ren, &bar);
    SDL_SetRenderDrawColor(a->ren, 255, 235, 120, 255);
    for (int c = 0; c < 2; c++)
        for (int r = 0; r < 7; r++) {
            int d = r < 4 ? r : 6 - r;                 /* 0 1 2 3 2 1 0 */
            SDL_Rect px = { x0 + c * (cw + gap) + d * s, y0 + r * s, s * 2, s };
            SDL_RenderFillRect(a->ren, &px);
        }
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
}

static void osd_draw(App *a)
{
    const char *msg = statekeys_osd_text(&a->sk);
    int ow = 0, oh = 0;
    if (SDL_GetRendererOutputSize(a->ren, &ow, &oh) != 0 || ow <= 0) return;
    int s = ow / 320;
    if (s < 2) s = 2;
    if (s > 6) s = 6;
    if (a->turbo) turbo_draw(a, ow, s);
    if (!msg || !*msg) return;
    int w = statekeys_text_width(msg, s);
    int x0 = (ow - w) / 2, y0 = oh / 10;
    SDL_Rect bar = { x0 - 4 * s, y0 - 3 * s, w + 8 * s, 7 * s + 6 * s };
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 190);
    SDL_RenderFillRect(a->ren, &bar);
    SDL_SetRenderDrawColor(a->ren, 255, 235, 120, 255);
    int x = x0;
    for (const char *p = msg; *p; p++, x += 6 * s) {
        const uint8_t *gl = statekeys_glyph(*p);
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if (gl[col] & (1 << row)) {
                    SDL_Rect px = { x + col * s, y0 + row * s, s, s };
                    SDL_RenderFillRect(a->ren, &px);
                }
    }
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
}


/* ------------------------------------------------ the M-key map viewer */
/* The current cavern map, painted from the game's own tiles (mapview.c) into a
 * texture when the viewer opens and drawn here, in the presentation layer only:
 * the engine framebuffer is never touched, so traces and `make verify` cannot
 * see it.  While it is up frame_wait does not return, so no game frame runs. */
static void mv_text(App *a, int x, int y, int s, const char *msg, int r, int gr, int b)
{
    SDL_SetRenderDrawColor(a->ren, (Uint8)r, (Uint8)gr, (Uint8)b, 255);
    for (const char *p = msg; *p; p++, x += 6 * s) {
        const uint8_t *gl = statekeys_glyph(*p);
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if (gl[col] & (1 << row)) {
                    SDL_Rect px = { x + col * s, y + row * s, s, s };
                    SDL_RenderFillRect(a->ren, &px);
                }
    }
}

/* What the viewer annotates (mapview.h, "Annotations"): computed once when it
 * opens, from the game's own records.  The world (every map's doors) loads on
 * first use and stays. */
static struct {
    MapViewWorld world; int world_ok;
    int cur;                                        /* the shown map's index in the world, or -1 */
    MapViewDoorLabel lab[MAPVIEW_MAX_DOORS];
    MapViewRun runs[512]; int nruns;
    MapViewSpan spans[256]; int nspans;
    MapViewItem items[MAPVIEW_MAX_ITEMS]; int nitems, ntaken;
    int has_belt, has_rock, has_drop;
} mv_ann;

static void mv_annotate(App *a, Game *g)
{
    const Map *m = g->map;
    if (!mv_ann.world_ok) { mv_ann.world_ok = mapview_world_load(&mv_ann.world, a->sh.dir) > 0 ? 1 : -1; }
    memset(&mv_ann.lab, 0, sizeof mv_ann.lab);
    mv_ann.cur = -1; mv_ann.nitems = mv_ann.ntaken = 0;
    if (mv_ann.world_ok > 0) {
        mv_ann.cur = mapview_world_find(&mv_ann.world, m->name);
        if (mv_ann.cur >= 0) {
            mapview_world_use_doors(&mv_ann.world, mv_ann.cur, m);
            mapview_door_labels(&mv_ann.world, mv_ann.cur, mv_ann.lab);
            mv_ann.nitems = mapview_items(&mv_ann.world.m[mv_ann.cur], g->obj, g->nobj, g->page,
                                          mv_ann.items, MAPVIEW_MAX_ITEMS);
        }
    }
    for (int i = 0; i < mv_ann.nitems; i++) mv_ann.ntaken += mv_ann.items[i].taken;
    mv_ann.nruns = mapview_runs(m, g->tiles, mv_ann.runs, 512);
    mv_ann.has_belt = mv_ann.has_rock = mv_ann.has_drop = 0;
    for (int i = 0; i < mv_ann.nruns; i++) if (mv_ann.runs[i].kind >= MVC_BELT_L) mv_ann.has_belt = 1;
    for (int i = 0; i < mv_ann.nitems; i++) {
        mv_ann.has_rock |= mv_ann.items[i].kind == MVI_ROCK;
        mv_ann.has_drop |= mv_ann.items[i].kind == MVI_DROP;
    }
    mv_ann.nspans = 0;
    for (int i = 0; i < m->nfix && mv_ann.nspans < 256; i++)
        if (mapview_fixture_span(m, &m->fix[i], &mv_ann.spans[mv_ann.nspans])) mv_ann.nspans++;
}

static void mv_close(App *a)
{
    a->mv_open = 0; a->mv_g = NULL;
    if (a->mv_tex) { SDL_DestroyTexture(a->mv_tex); a->mv_tex = NULL; }
}

/* #142: the viewer's chrome scale and its map area, shared by drawing and input so a gesture lands where it was
 * drawn.  A phone gets bigger text (its pixels are small). */
static int mv_scale(const App *a, int ow)
{
    int s = a->mv_touch ? ow / 260 : ow / 400;
    if (s < 2) s = 2;
    if (s > (a->mv_touch ? 6 : 4)) s = a->mv_touch ? 6 : 4;
    return s;
}
static void mv_area(const App *a, int ow, int oh, int *ay, int *ah)
{
    int s = mv_scale(a, ow), top = 12 * s, bot = a->mv_bot > 0 ? a->mv_bot : 12 * s;
    *ay = top; *ah = oh - top - bot;
}
static int mv_layout(const App *a, MapViewLayout *L, int ow, int oh)
{
    int ay, ah;
    mv_area(a, ow, oh, &ay, &ah);
    MapViewLayout F;
    mapview_layout(&F, 0, ay, ow, ah, a->mv_g->map->width, MAP_ROWS);
    mapview_layout_cs(L, 0, ay, ow, ah, a->mv_g->map->width, MAP_ROWS, a->mv_cs > F.cs ? a->mv_cs : 0);
    return F.cs;
}
static int mv_cs_max(int ow, int oh) { int m = (ow < oh ? ow : oh) / 8; return m > MAPVIEW_CS_ZOOM_MAX ? MAPVIEW_CS_ZOOM_MAX : m; }
/* zoom to `cs` (0 = the fit) keeping the map cell under window pixel (fx, fy) where it is */
static void mv_zoom_to(App *a, int cs, int fx, int fy)
{
    int ow = 0, oh = 0;
    if (!a->mv_g || SDL_GetRendererOutputSize(a->ren, &ow, &oh) != 0 || ow <= 0) return;
    MapViewLayout L;
    mv_layout(a, &L, ow, oh);
    int col = a->mv_ox + (fx - L.x0) / L.cs, row = a->mv_oy + (fy - L.y0) / L.cs;
    int fit = mv_layout(a, &L, ow, oh), mx = mv_cs_max(ow, oh);
    if (cs > mx) cs = mx;
    a->mv_cs = cs > fit ? cs : 0;
    mv_layout(a, &L, ow, oh);
    a->mv_ox = col - (fx - L.x0) / L.cs; a->mv_oy = row - (fy - L.y0) / L.cs;
    mapview_pan(&L, &a->mv_ox, &a->mv_oy, 0, 0);
}
static void mv_zoom_step_at(App *a, int dir, int fx, int fy)
{
    int ow = 0, oh = 0;
    if (!a->mv_g || SDL_GetRendererOutputSize(a->ren, &ow, &oh) != 0 || ow <= 0) return;
    MapViewLayout L;
    int fit = mv_layout(a, &L, ow, oh);
    mv_zoom_to(a, mapview_zoom_step(a->mv_cs, dir, fit, mv_cs_max(ow, oh)), fx, fy);
}
/* pan by window pixels (a drag): the map follows the finger */
static void mv_drag(App *a, int dx, int dy)
{
    int ow = 0, oh = 0;
    if (!a->mv_g || SDL_GetRendererOutputSize(a->ren, &ow, &oh) != 0 || ow <= 0) return;
    MapViewLayout L;
    mv_layout(a, &L, ow, oh);
    a->mv_dax += dx; a->mv_day += dy;
    int cx = a->mv_dax / L.cs, cy = a->mv_day / L.cs;
    a->mv_dax -= cx * L.cs; a->mv_day -= cy * L.cs;
    if (cx || cy) mapview_pan(&L, &a->mv_ox, &a->mv_oy, -cx, -cy);
}
/* the close button a touch-opened viewer draws at the header's right end */
static SDL_Rect mv_close_rect(const App *a, int ow)
{
    int s = mv_scale(a, ow), h = 12 * s;
    SDL_Rect r = { ow - 3 * h / 2, 0, 3 * h / 2, h };
    return r;
}

static void mv_open_cavern(App *a, Game *g)
{
    const Map *m = g->map;
    if (!m || m->width < 1) return;
    uint32_t *px = malloc((size_t)m->width * 8 * MAP_ROWS * 8 * 4);
    if (!px) return;
    if (mapview_raster(px, m, g->tiles) == 0) {
        a->mv_tex = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, m->width * 8, MAP_ROWS * 8);
        if (a->mv_tex) {
            SDL_UpdateTexture(a->mv_tex, NULL, px, m->width * 8 * 4);
            a->mv_open = 1; a->mv_g = g; a->mv_center = 1;
            a->mv_touch = touch_visible(&a->touch);
            touch_release(&a->touch);            /* the map takes the fingers while it is up */
            a->mv_fn = 0; a->mv_dax = a->mv_day = 0; a->mv_bot = 0;
            a->mv_cs = 0;
            if (a->mv_touch) {                   /* a phone opens zoomed in: every row, the hero's stretch of columns */
                int ow = 0, oh = 0;
                if (SDL_GetRendererOutputSize(a->ren, &ow, &oh) == 0 && ow > 0) {
                    int ay, ah;
                    mv_area(a, ow, oh, &ay, &ah);
                    a->mv_cs = ah / MAP_ROWS;
                    int mx = mv_cs_max(ow, oh);
                    if (a->mv_cs > mx) a->mv_cs = mx;
                }
            }
            mv_annotate(a, g);
        } else fprintf(stderr, "[map] texture: %s\n", SDL_GetError());
    }
    free(px);
}

/* #142: fingers on the open viewer -- one drags the map, two pinch-zoom it round their midpoint, a double tap
 * re-centres on the hero, the header's X closes it.  Returns 1 when taken (always, while it is up). */
static int mv_finger(App *a, const SDL_TouchFingerEvent *f, int ow, int oh)
{
    int x = (int)(f->x * ow), y = (int)(f->y * oh);
    int i = a->mv_fn > 0 && a->mv_fid[0] == (long long)f->fingerId ? 0 : a->mv_fn > 1 && a->mv_fid[1] == (long long)f->fingerId ? 1 : -1;
    if (f->type == SDL_FINGERDOWN) {
        if (a->mv_fn == 0) {
            SDL_Rect r = mv_close_rect(a, ow);
            if (a->mv_touch && x >= r.x && y < r.y + r.h) { mv_close(a); return 1; }
            a->mv_tap_x = x; a->mv_tap_y = y; a->mv_tap_t = SDL_GetTicks(); a->mv_moved = 0;
        }
        if (a->mv_fn >= 2) return 1;
        i = a->mv_fn++;
        a->mv_fid[i] = (long long)f->fingerId; a->mv_fx[i] = x; a->mv_fy[i] = y;
        if (a->mv_fn == 2) {
            int dx = a->mv_fx[1] - a->mv_fx[0], dy = a->mv_fy[1] - a->mv_fy[0];
            MapViewLayout L;
            mv_layout(a, &L, ow, oh);
            a->mv_pd0 = (int)SDL_sqrt((double)dx * dx + (double)dy * dy); a->mv_pcs0 = L.cs; a->mv_moved = 1;
        }
        return 1;
    }
    if (i < 0) return 1;
    if (f->type == SDL_FINGERMOTION) {
        int px = a->mv_fx[i], py = a->mv_fy[i];
        a->mv_fx[i] = x; a->mv_fy[i] = y;
        if (a->mv_fn == 1) {
            int tx = x - a->mv_tap_x, ty = y - a->mv_tap_y;
            if (tx * tx + ty * ty > (ow / 40) * (ow / 40)) a->mv_moved = 1;
            if (a->mv_moved) mv_drag(a, x - px, y - py);
        } else if (a->mv_pd0 > 0) {
            int dx = a->mv_fx[1] - a->mv_fx[0], dy = a->mv_fy[1] - a->mv_fy[0];
            double d = SDL_sqrt((double)dx * dx + (double)dy * dy);
            int cs = (int)(a->mv_pcs0 * d / a->mv_pd0 + 0.5);
            mv_zoom_to(a, cs, (a->mv_fx[0] + a->mv_fx[1]) / 2, (a->mv_fy[0] + a->mv_fy[1]) / 2);
        }
        return 1;
    }
    /* up */
    if (a->mv_fn == 1 && !a->mv_moved && SDL_GetTicks() - a->mv_tap_t < 300) {
        Uint32 now = SDL_GetTicks();
        if (a->mv_last_tap && now - a->mv_last_tap < 400) { a->mv_center = 1; a->mv_last_tap = 0; }
        else a->mv_last_tap = now;
    }
    if (i == 0 && a->mv_fn == 2) { a->mv_fid[0] = a->mv_fid[1]; a->mv_fx[0] = a->mv_fx[1]; a->mv_fy[0] = a->mv_fy[1]; }
    a->mv_fn--;
    a->mv_dax = a->mv_day = 0;
    return 1;
}

/* M pressed (or the touch button): open in a cavern, say so in a town, close if up */
static void mv_toggle(App *a, Game *g)
{
    if (a->mv_open) { mv_close(a); return; }
    if (a->paused) return;
    if (a->scene == 1 && g) mv_open_cavern(a, g);
    else if (a->scene == 2) a->mv_note_until = SDL_GetTicks() + 1800;
}

/* one marker: a square of `r` pixels around the centre of map cell (col,row) */
static void mv_marker(App *a, const MapViewLayout *L, int col, int row, int half, int fill, int r, int gr, int b)
{
    int px, py;
    if (!mapview_cell_to_px(L, a->mv_ox, a->mv_oy, col, row, &px, &py)) return;
    SDL_Rect q = { px + L->cs / 2 - half, py + L->cs / 2 - half, half * 2, half * 2 };
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    if (fill) { SDL_SetRenderDrawColor(a->ren, (Uint8)r, (Uint8)gr, (Uint8)b, 150); SDL_RenderFillRect(a->ren, &q); }
    SDL_SetRenderDrawColor(a->ren, (Uint8)r, (Uint8)gr, (Uint8)b, 255);
    SDL_RenderDrawRect(a->ren, &q);
    SDL_Rect q2 = { q.x - 1, q.y - 1, q.w + 2, q.h + 2 };
    SDL_RenderDrawRect(a->ren, &q2);
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
}

/* ---- annotation drawing.  Every helper takes map cells and goes through
 * mapview_cell_to_px, so the wrap seam and the pan are handled in one place;
 * a cell that is not in view draws nothing. */
typedef struct { int r, g, b; } MvCol;
static const MvCol MV_DOOR = {255, 205, 40}, MV_TOWN = {80, 220, 255}, MV_LOCK = {255, 100, 60},
                   MV_WIND = {110, 255, 120}, MV_BELT = {255, 150, 50}, MV_LIFT = {235, 235, 255},
                   MV_PLAT = {150, 190, 255}, MV_GATE = {255, 190, 120}, MV_YOU = {255, 50, 50};

static void mv_col(App *a, MvCol c, int alpha) { SDL_SetRenderDrawColor(a->ren, (Uint8)c.r, (Uint8)c.g, (Uint8)c.b, (Uint8)alpha); }

/* the centre of a cell in window pixels */
static int mv_centre(App *a, const MapViewLayout *L, int col, int row, int *x, int *y)
{
    int px, py;
    if (!mapview_cell_to_px(L, a->mv_ox, a->mv_oy, mapview_wrap(col, L->mw), mapview_wrap(row, L->mh), &px, &py)) return 0;
    *x = px + L->cs / 2; *y = py + L->cs / 2;
    return 1;
}

/* a straight run of thickness t along one axis between two window points */
static void mv_bar(App *a, int x1, int y1, int x2, int y2, int t)
{
    SDL_Rect q = { x1 < x2 ? x1 : x2, y1 < y2 ? y1 : y2, abs(x2 - x1) + 1, abs(y2 - y1) + 1 };
    if (q.h == 1) { q.y -= t / 2; q.h = t; } else { q.x -= t / 2; q.w = t; }
    SDL_RenderFillRect(a->ren, &q);
}

/* a filled arrowhead whose tip is at (x,y), pointing along the axis vector (dx,dy) */
static void mv_head(App *a, int x, int y, int dx, int dy, int len, int t)
{
    (void)t;
    for (int k = 0; k < len; k++) {
        SDL_Rect q = dx ? (SDL_Rect){ x - dx * k, y - k, 1, 2 * k + 1 } : (SDL_Rect){ x - k, y - dy * k, 2 * k + 1, 1 };
        SDL_RenderFillRect(a->ren, &q);
    }
}

/* the air: a tint over the cells and arrows along them, a head at the leading end
 * and one every few cells so a long run reads as a flow */
static void mv_run(App *a, const MapViewLayout *L, const MapViewRun *u)
{
    int belt = u->kind >= MVC_BELT_L;
    MvCol c = belt ? MV_BELT : MV_WIND;
    int vert = u->kind == MVC_UP;
    int cs = L->cs, t = cs >= 10 ? 3 : cs >= 5 ? 2 : 1, hl = cs >= 8 ? cs / 2 + 1 : 4;
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a->ren, (Uint8)c.r, (Uint8)c.g, (Uint8)c.b, 45);
    for (int r = u->r0; r <= u->r1; r++)
        for (int cc = u->c0; cc <= u->c1; cc++) {
            int px, py;
            if (mapview_cell_to_px(L, a->mv_ox, a->mv_oy, cc, r, &px, &py)) {
                SDL_Rect q = { px, py, cs, cs };
                SDL_RenderFillRect(a->ren, &q);
            }
        }
    mv_col(a, c, 235);
    if (!vert) {
        int dir = (u->kind == MVC_RIGHT || u->kind == MVC_BELT_R) ? 1 : -1;
        int h = u->r1 - u->r0 + 1;
        for (int r = h <= 2 ? u->r0 : u->r0 + 1; r <= u->r1; r += 3) {
            int xa, ya, xb, yb;
            int ca = dir > 0 ? u->c0 : u->c1, cb = dir > 0 ? u->c1 : u->c0;      /* tail, tip */
            for (int cc = u->c0; cc <= u->c1; cc++)
                if (mv_centre(a, L, cc, r, &xa, &ya)) mv_bar(a, xa - cs / 2, ya, xa + cs / 2, ya, t);
            for (int cc = cb; dir > 0 ? cc >= ca + 1 : cc <= ca - 1; cc -= dir * 6)
                if (mv_centre(a, L, cc, r, &xb, &yb)) mv_head(a, xb + dir * cs / 2, yb, dir, 0, hl, t);
        }
    } else {
        int w = u->c1 - u->c0 + 1;
        for (int cc = w <= 2 ? u->c0 : u->c0 + 1; cc <= u->c1; cc += 3) {
            int x, y;
            for (int r = u->r0; r <= u->r1; r++)
                if (mv_centre(a, L, cc, r, &x, &y)) mv_bar(a, x, y - cs / 2, x, y + cs / 2, t);
            for (int r = u->r0; r <= u->r1 - 1; r += 6)
                if (mv_centre(a, L, cc, r, &x, &y)) mv_head(a, x, y - cs / 2, 0, -1, hl, t);
        }
    }
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
}

/* a lift's, gate's or platform's travel: a line through the swept cells with a
 * bar across each end and heads at the ends it can reach */
static void mv_span(App *a, const MapViewLayout *L, const MapViewSpan *s)
{
    int cs = L->cs, t = cs >= 10 ? 3 : cs >= 5 ? 2 : 1, hl = cs >= 8 ? cs / 2 + 1 : 4;
    MvCol c = s->kind == MVF_PLATFORM ? MV_PLAT : s->kind == MVF_GATE ? MV_GATE : MV_LIFT;
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    mv_col(a, c, 240);
    int x, y, x2, y2;
    if (s->vertical) {
        int cc = s->col + 1;
        for (int k = 0; k < s->h; k++)
            if (mv_centre(a, L, cc, s->row + k, &x, &y)) mv_bar(a, x, y - cs / 2, x, y + cs / 2, t);
        if (mv_centre(a, L, s->col, s->row, &x, &y) && mv_centre(a, L, s->col + 2, s->row, &x2, &y2))
            mv_bar(a, x - cs / 2, y - cs / 2, x2 + cs / 2, y - cs / 2, t);
        if (mv_centre(a, L, s->col, s->row + s->h - 1, &x, &y) && mv_centre(a, L, s->col + 2, s->row + s->h - 1, &x2, &y2))
            mv_bar(a, x - cs / 2, y + cs / 2, x2 + cs / 2, y + cs / 2, t);
        if (mv_centre(a, L, cc, s->row + s->h - 1, &x, &y)) mv_head(a, x, y + cs / 2, 0, 1, hl, t);
        if (!s->oneway && mv_centre(a, L, cc, s->row, &x, &y)) mv_head(a, x, y - cs / 2, 0, -1, hl, t);
    } else {
        for (int k = 0; k < s->w; k++)
            if (mv_centre(a, L, s->col + k, s->row, &x, &y)) mv_bar(a, x - cs / 2, y, x + cs / 2, y, t);
        if (mv_centre(a, L, s->col, s->row, &x, &y)) { mv_bar(a, x - cs / 2, y - cs, x - cs / 2, y + cs, t); mv_head(a, x - cs / 2, y, -1, 0, hl, t); }
        if (mv_centre(a, L, s->col + s->w - 1, s->row, &x, &y)) { mv_bar(a, x + cs / 2, y - cs, x + cs / 2, y + cs, t); mv_head(a, x + cs / 2, y, 1, 0, hl, t); }
    }
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
}

/* labels avoid each other: a new one slides up until it clears the placed ones */
typedef struct { SDL_Rect r[160]; int n; } MvPlaced;

static void mv_label(App *a, MvPlaced *pl, const SDL_Rect *clip, int cx, int top, int s, const char *txt, MvCol c, int alpha)
{
    if (!txt || !*txt) return;
    int w = statekeys_text_width(txt, s), h = 7 * s;
    SDL_Rect q = { cx - w / 2, top - h - 2, w, h };
    for (int tries = 0; tries < 8; tries++) {
        int hit = 0;
        for (int i = 0; i < pl->n && !hit; i++) if (SDL_HasIntersection(&q, &pl->r[i])) hit = 1;
        if (!hit) break;
        q.y -= h + 2;
    }
    if (q.x < clip->x) q.x = clip->x;
    if (q.x + w > clip->x + clip->w) q.x = clip->x + clip->w - w;
    if (q.y < clip->y || q.y + h > clip->y + clip->h) return;
    if (pl->n < 160) pl->r[pl->n++] = (SDL_Rect){ q.x - 1, q.y - 1, q.w + 2, q.h + 2 };
    SDL_Rect plate = { q.x - 2, q.y - 1, w + 4, h + 2 };
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 175);
    SDL_RenderFillRect(a->ren, &plate);
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
    mv_text(a, q.x, q.y, s, txt, c.r * alpha / 255, c.g * alpha / 255, c.b * alpha / 255);
}

static MvCol mv_item_col(int kind)
{
    switch (kind) {
    case MVI_CHEST: return (MvCol){255, 185, 40};
    case MVI_KEY: case MVI_LION: return (MvCol){255, 255, 110};
    case MVI_POTION: case MVI_FULL: return (MvCol){255, 140, 220};
    case MVI_SHOES: case MVI_CREST: return (MvCol){190, 150, 255};
    case MVI_ALMAS: return (MvCol){120, 230, 255};
    case MVI_MSG: return (MvCol){255, 185, 40};
    case MVI_ROCK: return (MvCol){175, 175, 175};
    default: return (MvCol){255, 150, 60};
    }
}
static char mv_item_letter(int kind)
{
    static const char L[] = "CKLPFSHAMR";
    return kind >= 0 && kind <= MVI_ROCK ? L[kind] : 'V';
}

static void mv_item(App *a, const MapViewLayout *L, MvPlaced *pl, const SDL_Rect *clip, int as, const MapViewItem *it)
{
    int x, y, cs = L->cs;
    if (!mv_centre(a, L, it->col, it->row, &x, &y)) return;
    MvCol c = mv_item_col(it->kind);
    int dim = it->taken, big = it->kind != MVI_ROCK && it->kind != MVI_DROP;
    int half = big ? (cs < 5 ? 3 : cs / 2 + 1) : (cs < 5 ? 2 : cs / 3 + 1);
    SDL_Rect q = { x - half, y - half, half * 2, half * 2 };
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 200);
    SDL_Rect o = { q.x - 1, q.y - 1, q.w + 2, q.h + 2 };
    SDL_RenderFillRect(a->ren, &o);
    mv_col(a, c, dim ? 70 : 255);
    SDL_RenderFillRect(a->ren, &q);
    if (it->kind == MVI_DROP) {                                    /* a floor that gives way: a hole */
        SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 220);
        SDL_Rect hole = { x - half / 2, y - half / 2, half, half };
        SDL_RenderFillRect(a->ren, &hole);
    }
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
    if (big && cs >= 8 && !dim) {
        char ch[2] = { mv_item_letter(it->kind), 0 };
        mv_text(a, x - 2, y - 3, 1, ch, 10, 10, 10);
    }
    if (it->label[0]) mv_label(a, pl, clip, x, q.y - 1, as, it->label, c, dim ? 110 : 255);
}

static void mv_door_labels(App *a, const MapViewLayout *L, MvPlaced *pl, const SDL_Rect *clip, int as)
{
    const Map *m = a->mv_g->map;
    for (int i = 0; i < m->ndoors && mv_ann.cur >= 0; i++) {
        int x, y;
        if (!mv_centre(a, L, m->doors[i].col % m->width, m->doors[i].row & 0x3F, &x, &y)) continue;
        const MapViewDoorLabel *dl = &mv_ann.lab[i];
        MvCol c = dl->kind == MVD_TOWN ? MV_TOWN : !(m->doors[i].letter & 0x80) ? MV_LOCK : MV_DOOR;
        int dh = L->cs < 6 ? 3 : L->cs / 2 + 1;
        mv_label(a, pl, clip, x, y - dh - 1, as, dl->text, c, 255);
    }
}

typedef struct { const char *text; MvCol c; int swatch; int w; } MvLegend;      /* swatch: 0 none, 1 square, 2 arrow, 3 line */

static void mv_draw(App *a)
{
    int ow = 0, oh = 0;
    if (SDL_GetRendererOutputSize(a->ren, &ow, &oh) != 0 || ow <= 0) return;
    Uint32 now = SDL_GetTicks();
    if (a->mv_note_until && (int)(a->mv_note_until - now) > 0) {
        int s = ow / 320; if (s < 2) s = 2; if (s > 6) s = 6;
        const char *msg = "No map in town";
        int w = statekeys_text_width(msg, s), x0 = (ow - w) / 2, y0 = oh / 10;
        SDL_Rect bar = { x0 - 4 * s, y0 - 3 * s, w + 8 * s, 13 * s };
        SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 190);
        SDL_RenderFillRect(a->ren, &bar);
        SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
        mv_text(a, x0, y0, s, msg, 255, 235, 120);
    }
    if (!a->mv_open || !a->mv_g || !a->mv_tex) return;
    Game *g = a->mv_g;
    const Map *m = g->map;
    int s = mv_scale(a, ow);
    int top = 12 * s;

    /* the legend: what this map has, in priority order; as many as fit on up to two lines */
    MapViewLayout L;
    a->mv_bot = 12 * s;
    mv_layout(a, &L, ow, oh);
    int pan = L.pan_x || L.pan_y;
    MvLegend lg[18]; int nl = 0;
    if (a->mv_touch) {
        lg[nl++] = (MvLegend){ "X / BACK  CLOSE", {200, 200, 200}, 0, 0 };
        lg[nl++] = (MvLegend){ "PINCH  ZOOM", {200, 200, 200}, 0, 0 };
        if (pan) lg[nl++] = (MvLegend){ "DRAG  PAN", {200, 200, 200}, 0, 0 };
        lg[nl++] = (MvLegend){ "DOUBLE-TAP  YOU", {200, 200, 200}, 0, 0 };
    } else {
        lg[nl++] = (MvLegend){ "M / ESC  BACK", {200, 200, 200}, 0, 0 };
        lg[nl++] = (MvLegend){ "+ -  ZOOM", {200, 200, 200}, 0, 0 };
        if (pan) lg[nl++] = (MvLegend){ "ARROWS  PAN", {200, 200, 200}, 0, 0 };
    }
    lg[nl++] = (MvLegend){ "YOU", MV_YOU, 1, 0 };
    lg[nl++] = (MvLegend){ "DOOR", MV_DOOR, 1, 0 };
    lg[nl++] = (MvLegend){ "TOWN", MV_TOWN, 1, 0 };
    lg[nl++] = (MvLegend){ "LOCKED", MV_LOCK, 1, 0 };
    lg[nl++] = (MvLegend){ "1 A  DOOR PAIRS", {200, 200, 200}, 0, 0 };
    int has_wind = 0, has_up = 0;
    for (int i = 0; i < mv_ann.nruns; i++) { if (mv_ann.runs[i].kind < MVC_BELT_L) has_wind = 1; if (mv_ann.runs[i].kind == MVC_UP) has_up = 1; }
    (void)has_up;
    if (has_wind) lg[nl++] = (MvLegend){ "CURRENT", MV_WIND, 2, 0 };
    int has_lift = 0, has_plat = 0, has_gate = 0;
    for (int i = 0; i < mv_ann.nspans; i++) {
        has_lift |= mv_ann.spans[i].kind == MVF_ELEVATOR; has_plat |= mv_ann.spans[i].kind == MVF_PLATFORM;
        has_gate |= mv_ann.spans[i].kind == MVF_GATE;
    }
    if (has_lift) lg[nl++] = (MvLegend){ "LIFT", MV_LIFT, 3, 0 };
    if (has_plat) lg[nl++] = (MvLegend){ "PLATFORM", MV_PLAT, 3, 0 };
    if (mv_ann.nitems) lg[nl++] = (MvLegend){ "ITEM", mv_item_col(MVI_CHEST), 1, 0 };
    if (mv_ann.ntaken) lg[nl++] = (MvLegend){ "TAKEN", {110, 90, 30}, 1, 0 };
    if (has_gate) lg[nl++] = (MvLegend){ "GATE DROPS", MV_GATE, 3, 0 };
    if (mv_ann.has_belt) lg[nl++] = (MvLegend){ "BELT", MV_BELT, 2, 0 };
    if (mv_ann.has_rock) lg[nl++] = (MvLegend){ "ROCK", mv_item_col(MVI_ROCK), 1, 0 };
    if (mv_ann.has_drop) lg[nl++] = (MvLegend){ "FLOOR GIVES", mv_item_col(MVI_DROP), 1, 0 };
    int widths[18], line[18];
    for (int i = 0; i < nl; i++) widths[i] = statekeys_text_width(lg[i].text, s) + (lg[i].swatch ? 4 * s : 0);
    int fit = mapview_legend_fit(widths, nl, ow - 8 * s, 4 * s, 2, line);
    if (fit < 1) { fit = 1; line[0] = 0; }                     /* the way out is always shown */
    int lines = line[fit - 1] + 1;
    int bot = (lines * 9 + 3) * s;

    a->mv_bot = bot;
    mv_layout(a, &L, ow, oh);
    int hc = game_hero_map_col(g), hr = game_hero_map_row(g);
    if (a->mv_center) { mapview_center(&L, hc + 1, hr + 1, &a->mv_ox, &a->mv_oy); a->mv_center = 0; }
    mapview_pan(&L, &a->mv_ox, &a->mv_oy, 0, 0);          /* a resize may have changed what can pan */

    SDL_SetRenderDrawColor(a->ren, 5, 6, 10, 255);
    SDL_RenderClear(a->ren);
    SDL_SetTextureScaleMode(a->mv_tex, L.cs < MAPVIEW_CELL_PX ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    MapViewSeg xs[2], ys[2];
    int nx = mapview_segments(a->mv_ox, L.vw, L.mw, xs), ny = mapview_segments(a->mv_oy, L.vh, L.mh, ys);
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            SDL_Rect src = { xs[i].src * 8, ys[j].src * 8, xs[i].len * 8, ys[j].len * 8 };
            SDL_Rect dst = { L.x0 + xs[i].dst * L.cs, L.y0 + ys[j].dst * L.cs, xs[i].len * L.cs, ys[j].len * L.cs };
            SDL_RenderCopy(a->ren, a->mv_tex, &src, &dst);
        }
    int as = s >= 3 && L.cs >= 5 ? 2 : 1;                      /* annotation text: smaller than the chrome's, and 1x on the densest maps */
    SDL_Rect clip = { L.x0, L.y0, L.vw * L.cs, L.vh * L.cs };
    SDL_RenderSetClipRect(a->ren, &clip);                      /* annotations never spill into the header or footer */
    for (int i = 0; i < mv_ann.nruns; i++) mv_run(a, &L, &mv_ann.runs[i]);
    for (int i = 0; i < mv_ann.nspans; i++) mv_span(a, &L, &mv_ann.spans[i]);
    int dh = L.cs < 6 ? 3 : L.cs / 2 + 1;
    for (int i = 0; i < m->ndoors; i++) {
        const Door *d = &m->doors[i];
        int town = (d->dest_map & 0x80) != 0;
        int locked = !town && !(d->letter & 0x80);
        mv_marker(a, &L, d->col % m->width, d->row & 0x3F, dh, 1,
                  town ? MV_TOWN.r : locked ? MV_LOCK.r : MV_DOOR.r,
                  town ? MV_TOWN.g : locked ? MV_LOCK.g : MV_DOOR.g,
                  town ? MV_TOWN.b : locked ? MV_LOCK.b : MV_DOOR.b);
    }
    MvPlaced pl; pl.n = 0;
    for (int i = 0; i < mv_ann.nitems; i++) mv_item(a, &L, &pl, &clip, as, &mv_ann.items[i]);
    mv_door_labels(a, &L, &pl, &clip, as);
    int blink = (now / 350) & 1;
    int half = L.cs * 3 / 2; if (half < 6) half = 6;
    mv_marker(a, &L, (hc + 1) % m->width, (hr + 1) & 0x3F, half, blink, 255, 50, 50);
    { SDL_Rect full = { 0, 0, ow, oh }; SDL_RenderSetClipRect(a->ren, &full); SDL_RenderSetClipRect(a->ren, NULL); }

    char buf[160];
    const char *place = mv_ann.cur >= 0 ? mv_ann.world.m[mv_ann.cur].place : "";
    snprintf(buf, sizeof buf, "%s %s   HERO %d,%d   %dx%d", m->name, place, hc, hr, m->width, MAP_ROWS);
    mv_text(a, 4 * s, 3 * s, s, buf, 255, 235, 120);
    if (a->mv_touch) {                                         /* the close button */
        SDL_Rect r = mv_close_rect(a, ow);
        SDL_SetRenderDrawColor(a->ren, 60, 30, 30, 255);
        SDL_RenderFillRect(a->ren, &r);
        mv_text(a, r.x + (r.w - statekeys_text_width("X", s)) / 2, 3 * s, s, "X", 255, 255, 255);
    }
    int x[2] = { 4 * s, 4 * s };
    for (int i = 0; i < fit; i++) {
        int ln = line[i], y = oh - bot + (3 + 9 * ln) * s, xx = x[ln];
        if (lg[i].swatch) {
            SDL_SetRenderDrawColor(a->ren, (Uint8)lg[i].c.r, (Uint8)lg[i].c.g, (Uint8)lg[i].c.b, 255);
            SDL_Rect q = { xx, y + s, 3 * s, 5 * s };
            if (lg[i].swatch == 1) SDL_RenderFillRect(a->ren, &q);
            else if (lg[i].swatch == 3) { SDL_Rect l = { xx, y + 3 * s, 3 * s, s }; SDL_RenderFillRect(a->ren, &l); }
            else { SDL_Rect l = { xx, y + 3 * s, 3 * s, s }; SDL_RenderFillRect(a->ren, &l); mv_head(a, xx + 3 * s, y + 3 * s + s / 2, 1, 0, 2 * s, s); }
            xx += 4 * s;
        }
        mv_text(a, xx, y, s, lg[i].text, lg[i].swatch ? 200 : lg[i].c.r, lg[i].swatch ? 200 : lg[i].c.g, lg[i].swatch ? 200 : lg[i].c.b);
        x[ln] += widths[i] + 4 * s;
    }
}

/* keys while the viewer is up; returns 1 when consumed */
static int mv_key(App *a, const SDL_KeyboardEvent *k)
{
    if (input_event_match(&a->in, ACT_MAP, k) || input_event_match(&a->in, ACT_PAUSE, k)) {
        if (!k->repeat) mv_close(a);
        return 1;
    }
    int ow = 0, oh = 0;
    SDL_GetRendererOutputSize(a->ren, &ow, &oh);
    int step = 6;
    SDL_Keycode sym = k->keysym.sym;
    if (sym == SDLK_PLUS || sym == SDLK_EQUALS || sym == SDLK_KP_PLUS)   { mv_zoom_step_at(a, 1, ow / 2, oh / 2); return 1; }
    if (sym == SDLK_MINUS || sym == SDLK_KP_MINUS)                       { mv_zoom_step_at(a, -1, ow / 2, oh / 2); return 1; }
    MapViewLayout L;
    mv_layout(a, &L, ow, oh);
    step = L.vw / 8 > step ? L.vw / 8 : step;
    if (input_event_match(&a->in, ACT_LEFT, k))  { mapview_pan(&L, &a->mv_ox, &a->mv_oy, -step, 0); return 1; }
    if (input_event_match(&a->in, ACT_RIGHT, k)) { mapview_pan(&L, &a->mv_ox, &a->mv_oy, step, 0); return 1; }
    if (input_event_match(&a->in, ACT_UP, k))    { mapview_pan(&L, &a->mv_ox, &a->mv_oy, 0, -step); return 1; }
    if (input_event_match(&a->in, ACT_DOWN, k))  { mapview_pan(&L, &a->mv_ox, &a->mv_oy, 0, step); return 1; }
    if (k->keysym.sym == SDLK_HOME || k->keysym.sym == SDLK_0) { a->mv_center = 1; return 1; }
    return 0;
}

/* Blit the mode's RGB image (already uploaded to a->tex) through the selected
 * display filter and present it.  The content shape is the aspect-corrected
 * display size, or the framebuffer itself under --aspect 1:1; present.c owns
 * the sampling.  Presentation only: `make verify` never reaches this path. */
#ifndef __EMSCRIPTEN__
static void present_dump(App *a);
#endif
/* The cavern picture's shape: the view the wide setting and the zoom level give (render_zoom_view), or the stock
 * 320x200.  The window logical size is that picture at the driver's pixel aspect. */
static RenderView app_view(const App *a)
{
    RenderView none = {0, 0, 0, 0};
    return (a->wide && a->video == VID_MCGA) ? render_zoom_view(a->zoom) : none;
}

static void window_logical(const App *a, int *lw, int *lh)
{
    int vw, vh;
    video_size(a->video, &vw, &vh);
    int w = vw, h = vh;
    if (!a->square) video_display_size(a->video, &w, &h);
    const RenderView v = app_view(a);
    *lw = w * render_view_width(&v) / FB_W;
    *lh = h * render_view_height(&v) / FB_H;
}

/* The window follows the picture's shape when it is a plain window (not fullscreen or maximised), so a wider or
 * taller view is not just letterboxed away: the height stays, the width changes. */
static void window_follow_view(App *a)
{
#ifdef __EMSCRIPTEN__
    int lw, lh;                 /* #137: the page shapes the canvas; the backing size follows it (pump_events) */
    window_logical(a, &lw, &lh);
    if (lh > 0) web_view_aspect((double)lw / lh);
#elif defined(__ANDROID__)
    (void)a;                    /* the phone's window is the screen: resizing it only desynchronises SDL's idea of its
                                 * size from the real surface (a W press drew a fraction of the picture, zoomed in) */
#else
    if (a->win && !(SDL_GetWindowFlags(a->win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MAXIMIZED))) {
        int ww = 0, wh = 0, lw, lh;
        SDL_GetWindowSize(a->win, &ww, &wh);
        window_logical(a, &lw, &lh);
        if (ww > 0 && wh > 0 && lh > 0) SDL_SetWindowSize(a->win, wh * lw / lh, wh);
    }
#endif
}

/* #126 step 5: the wide view runs the wide simulation.  The E the game asks for (game_place / game_wide_sync ->
 * game_wide_for_map, which clamps it to the map and gives boss maps and rooms 0): WIDE_E_MAX while the wide view
 * is on, 0 otherwise -- and always 0 on the engine's own paths (trace, headless), whose wide is forced off.  A map
 * entry builds its ring at the requested E; a W press, or a state load that kept another E, re-lays the cavern
 * the hero is in out at the end of that frame (state_frame_done -> game_relayout, docs/WIDESCREEN.md §8.5).  The
 * zoom level is presentation only and never changes it. */

/* W: the wide cavern view on / off.  The window follows the picture's shape when it is a plain window
 * (not fullscreen or maximised), so the extra width is not just letterboxed away; the cavern itself
 * is redrawn on the next frame (at once while paused).  The wide simulation follows at the end of the
 * current frame (state_frame_done); while paused, when the game steps again. */
static void wide_toggle(App *a)
{
    a->wide = !a->wide;
    a->wide_dirty = 1;
    if (a->wide && a->video != VID_MCGA) {
        fprintf(stderr, "[video] wide: only the MCGA driver\n");
        statekeys_osd(&a->sk, "WIDE: MCGA ONLY");
        a->wide = 0;
        return;
    }
    Game *g = &a->sh.g;
    g->wide_req = (uint8_t)wide_sim_e(a);   /* the cavern's ring follows at the end of this frame (state_frame_done) */
    fprintf(stderr, "[video] wide: %s\n", a->wide ? "on" : "off");
    statekeys_osd(&a->sk, "WIDE %s", a->wide ? "ON" : "OFF");
    window_follow_view(a);
    PREFS_CHANGED(a);
}

/* Z: outside the wide view the crop of the decorative border, on / off.  In it the zoom levels, cropped ->
 * normal -> zoom-out 1 -> zoom-out 2 -> cropped (render.h): the level is the `zoom=` setting.  A level
 * left over from wide mode (2, 3) shows as "off" outside it. */
static void zoom_set(App *a, int level)
{
    if (a->wide && a->video == VID_MCGA) {
        a->zoom = level & 3;
        a->wide_dirty = 1;
        fprintf(stderr, "[video] zoom: %d (%s)\n", a->zoom, render_zoom_name(a->zoom, 1));
        statekeys_osd(&a->sk, "ZOOM: %s", render_zoom_name(a->zoom, 1));
        window_follow_view(a);
    } else {
        a->zoom = level == ZOOM_CROP ? ZOOM_CROP : ZOOM_NORMAL;
        fprintf(stderr, "[video] zoom: %s\n", a->zoom ? "on" : "off");
        statekeys_osd(&a->sk, "ZOOM %s", render_zoom_name(a->zoom, 0));
    }
    PREFS_CHANGED(a);
}
static void zoom_key(App *a)
{
    if (a->wide && a->video == VID_MCGA) {
        static const int next[ZOOM_LEVELS] = { [ZOOM_NORMAL] = ZOOM_OUT1, [ZOOM_CROP] = ZOOM_NORMAL, [ZOOM_OUT1] = ZOOM_OUT2, [ZOOM_OUT2] = ZOOM_CROP };
        zoom_set(a, next[a->zoom & 3]);
    } else zoom_set(a, a->zoom == ZOOM_CROP ? ZOOM_NORMAL : ZOOM_CROP);
}

/* F3 / V: the display filter (the key cycles it: integer -> sharp-bilinear -> smooth -> scanlines ->
 * soft-scanlines -> crt -> crt-curved); the menu (#139) sets it directly */
static void filter_set(App *a, int f)
{
    a->filter = ((f % FILTER_COUNT) + FILTER_COUNT) % FILTER_COUNT;
    fprintf(stderr, "[video] filter: %s\n", present_filter_name(a->filter));
    {   /* the on-screen confirmation names it (the OSD font is upper case) */
        char nm[24];
        snprintf(nm, sizeof nm, "%s", present_filter_name(a->filter));
        for (char *q = nm; *q; q++) if (*q >= 'a' && *q <= 'z') *q -= 32;
        statekeys_osd(&a->sk, "FILTER: %s", nm);
    }
    PREFS_CHANGED(a);
}

/* #161: the native display frame clock runs while smooth scrolling or the step lock wants it (fc_active says when it paces) */
static void fclock_follow(const App *a)
{
#ifndef __EMSCRIPTEN__
    fclock_want((a->smooth || a->smooth_lock) && !a->headless && !a->trace_f);
#else
    (void)a;
#endif
}

/* T: the smooth scrolling mode (off -> camera -> full -> soft -> hybrid -> off, #138, #161) */
static void smooth_set(App *a, int mode)
{
    a->smooth = mode;
    a->sm_live = 0; smooth_reset(&a->sm); smooth_town_reset(&a->tsm);
    fprintf(stderr, "[video] smooth scrolling: %s\n", smooth_mode_name(a->smooth));
    statekeys_osd(&a->sk, "SMOOTH: %s", smooth_mode_name(a->smooth));
    fclock_follow(a);
    PREFS_CHANGED(a);
}

/* #161 "Lock step to display" (the menu's Display row; --smooth-lock, smooth_lock= in the config): presentation pacing
 * only (the step sequence is the engine's; only its wall-clock pace moves to a whole number of refreshes), applies live */
static void smooth_lock_set(App *a, int on)
{
    a->smooth_lock = on != 0;
    a->lk_armed = 0; a->lk_step = a->lk_due = 0;
    fprintf(stderr, "[video] lock step to display: %s\n", a->smooth_lock ? "on" : "off");
    statekeys_osd(&a->sk, "LOCK STEP TO DISPLAY: %s", a->smooth_lock ? "ON" : "OFF");
    fclock_follow(a);
    PREFS_CHANGED(a);
}

#ifdef ZEL_MENU
/* #143 split step (the menu's Display row; --split-step, split_step= in the config): presentation only, applies live */
static const char *const SPLIT_NAME[SPLIT_MODES] = { "off", "sprites", "wipe" };
static void split_set(App *a, int v)
{
    a->split = v >= SPLIT_OFF && v < SPLIT_MODES ? v : SPLIT_OFF;
    a->split_now = a->split_pend = 0;
    fprintf(stderr, "[video] split step: %s\n", SPLIT_NAME[a->split]);
    statekeys_osd(&a->sk, "SPLIT STEP: %s", a->split == SPLIT_WIPE ? "WIPE" : a->split ? "SPRITES" : "OFF");
    PREFS_CHANGED(a);
}

/* #150 the Kioku Feather fix (the menu's Fixes row; --fix-feather, fix_feather= in the config): applies live */
static void fix_feather_set(App *a, int on)
{
    a->fix_feather = on != 0;
    a->sh.g.fix_feather = (uint8_t)a->fix_feather;
    fprintf(stderr, "[game] Kioku Feather to the last sage: %s\n", a->fix_feather ? "on" : "off");
    statekeys_osd(&a->sk, "FEATHER TO LAST SAGE: %s", a->fix_feather ? "ON" : "OFF");
    PREFS_CHANGED(a);
}

/* #148 fast shops and talk (the menu's row; --fast-talk, fast_talk= in the config): real-time pacing only, applies live */
static void fast_talk_set(App *a, int on)
{
    a->fast_talk = on != 0;
    fprintf(stderr, "[game] fast shops and talk: %s\n", a->fast_talk ? "on" : "off");
    statekeys_osd(&a->sk, "FAST SHOPS AND TALK: %s", a->fast_talk ? "ON" : "OFF");
    PREFS_CHANGED(a);
}
#endif

#ifdef ZEL_MENU
/* #152 Modern UI (the Game page's row; --modern-ui, modern_ui= in the config): presentation and input only, live */
static void modern_ui_set(App *a, int on)
{
    a->modern_ui = on != 0;
    a->menu.m.show = (a->menu.m.show & ~MENU_SHOW_MODERN) | (a->modern_ui ? MENU_SHOW_MODERN : 0);
    fprintf(stderr, "[ui] modern UI: %s\n", a->modern_ui ? "on" : "off");
    statekeys_osd(&a->sk, "MODERN UI: %s", a->modern_ui ? "ON" : "OFF");
    PREFS_CHANGED(a);
}
#endif

#ifdef HAVE_SDL
/* #154 Modern controls (the Game page's row; --modern-controls, modern_controls= in the config): input only, live.
 * The pad's default buttons swap to the Xbox-style set, the touch overlay takes the modern look and its JUMP
 * becomes its own input; the engine's Game.modern_jump follows it at the next step (present / town_present). */
static void modern_ctl_set(App *a, int on)
{
    a->modern_ctl = on != 0;
    input_set_modern(&a->in, a->modern_ctl);
    touch_set_controls(&a->touch, a->modern_ctl);
    autoatk_reset(&a->atk);
    fprintf(stderr, "[ui] modern controls: %s\n", a->modern_ctl ? "on" : "off");
    statekeys_osd(&a->sk, "MODERN CONTROLS: %s", a->modern_ctl ? "ON" : "OFF");
    PREFS_CHANGED(a);
}
#endif

/* F1 / F2 (STICK's own hotkeys): music and sound effects on / off */
static void music_set(App *a, int on) { music_on = on != 0; audio_music_enable(music_on); PREFS_CHANGED(a); }
static void sfx_set(App *a, int on)   { sfx_on = on != 0; audio_sfx_enable(sfx_on); PREFS_CHANGED(a); }

#ifdef ZEL_MENU
/* the pixel aspect (--aspect 4:3 / 1:1): presentation only, so it applies live (#139) */
static void aspect_set(App *a, int square)
{
    a->square = square != 0;
    fprintf(stderr, "[video] aspect: %s\n", a->square ? "1:1" : "4:3");
    statekeys_osd(&a->sk, "ASPECT %s", a->square ? "1:1" : "4:3");
    window_follow_view(a);
}
#endif

static void present_out(App *a, int sw, int sh, int dump);
static char pres_kind;                  /* #161 --smooth-log: what the next present is (SM V), 0 = a step's or a held picture */
#ifndef __EMSCRIPTEN__
static int fc_active(const App *a);
#endif
static void present_frame(App *a, int sw, int sh)
{
    a->pf_w = sw; a->pf_h = sh; a->pf_zoom = a->zoomable;
    if (turbo_skip(a)) return;               /* fast-forward: most pictures are never drawn */
    present_out(a, sw, sh, 1);
}
/* #143: put the picture already in a->tex on screen again, with the controls, OSD and map viewer as they are NOW.
 * Nothing of the game is redrawn and the fast-forward count is not touched, so the engine cannot tell; this is
 * what lets a finger on the stick show within one display refresh instead of at the next game step. */
static void present_hold(App *a, int dump)
{
    int z = a->zoomable;
    a->zoomable = a->pf_zoom;
    lat_held = 1;
    present_out(a, a->pf_w, a->pf_h, dump);
    lat_held = 0;
    a->zoomable = z;
}
#ifdef HAVE_SDL
static void speed_step(App *a, int dir);       /* #145: the touch strip's - / + */
#endif
/* Modern UI (#152): what the game is prompting for right now, so the touch strip shows those keys and
 * nothing else.  The original's prompts that read Y / N or digits, and where they live:
 *   - F7 "Restore Game / Sure?(Y/N)"     restore.c restore_key RS_CONFIRM (kernel [11E], STICK 092D): Y / N
 *   - F7 "Input name:" box               restore.c restore_key RS_PICK RK_CHAR (town.bin 7935): letters, digits
 *   - F9 "Speed change / Select 0-9:"    speed.c speed_key SP_DIGIT (kernel [114], read_digit 085E): a digit
 *   - the sage's save "Input name:"      shop.c kenj_name_edit (kenjpro A559, FF29 = Town.last_ascii): letters, digits
 * The shops' Yes / No questions (shop.c 74D3) are lists (stick + sword), and the sync dialog
 * (syncdlg.c) takes Up / Down / Enter: neither reads a key.  Step 2 (#152): under Modern UI each of
 * them also answers the stick, OK (sword) and BACK (magic), through prompt.c, from the pad, the touch
 * controls and the keyboard alike (rest_q REST_Q_PI entries, prompt_pin, town_present for the sage). */
#ifdef HAVE_SDL
static int touch_prompt_keys(const App *a)
{
    int k = 0;
    if (a->rest.state == RS_CONFIRM) k |= TK_YN;
    /* #152 step 2: the F7 picker needs no typing (the stick and a tap choose, SWORD loads), and the sage's
     * box offers NEW (the next free HERO1..9) besides the list; the strip only shows under Modern UI */
    if (a->spd.state == SP_DIGIT) k |= TK_DIGITS;
    if (shop_text_entry && !a->rest.state && !a->spd.state) k = TK_NEW;
    return k;
}
/* #152: a rest_q entry as a Modern UI input (PI_NONE: a key the dialog reads as before -- letters,
 * digits, Y / N, Space, Backspace) */
static int prompt_pin(int sym)
{
    if (sym & REST_Q_PI) return sym & 0xFF;
    switch (sym) {
    case SDLK_RETURN: case SDLK_KP_ENTER: return PI_OK;
    case SDLK_ESCAPE: return PI_BACK;
    case SDLK_UP: return PI_UP;       case SDLK_DOWN: return PI_DOWN;
    case SDLK_LEFT: return PI_LEFT;   case SDLK_RIGHT: return PI_RIGHT;
    default: return PI_NONE;
    }
}
/* #152: the pad's left stick alone (the d-pad comes as button events; ACT_UP's A must not move a list) */
static uint8_t pad_stick_dirs(App *a)
{
    if (!a->pad) return 0;
    int x = SDL_GameControllerGetAxis(a->pad, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(a->pad, SDL_CONTROLLER_AXIS_LEFTY);
    return (uint8_t)((y < -16000 ? DIR_UP : 0) | (y > 16000 ? DIR_DOWN : 0) | (x < -16000 ? DIR_LEFT : 0) | (x > 16000 ? DIR_RIGHT : 0));
}
/* #152: type the next free HERO1..HERO9 into the sage's name box, as a keyboard would: the bytes go to
 * FF29 (Town.last_ascii) one a poll (town_present), Backspaces first when the box holds a name */
static void sage_new_name(App *a)
{
    const Shop *sp = a->sh.town.shop;
    if (!sp || !shop_text_entry) return;
    char nm[9];
    prompt_default_name(&sp->kj_files[0][0], sizeof sp->kj_files[0], sp->kj_nfiles, nm);
    a->name_qn = prompt_name_keys(nm, sp->kj_len != 0, a->name_q, (int)sizeof a->name_q);
    statekeys_osd(&a->sk, "NAME %s", nm);
}
/* ...and what SWORD / MAGIC say meanwhile (Modern UI only; classic keeps PICK / DEL) */
static int touch_prompt_labels(const App *a)
{
    if (!a->modern_ui) return TL_CLASSIC;
    if (a->rest.state == RS_CONFIRM) return TL_YESNO;
    if (a->rest.state || a->spd.state || a->sync_dlg) return TL_OKBACK;
    if (shop_text_entry) return TL_PICKBACK;
    return TL_CLASSIC;
}
/* the prompt that is up, for its hint line (PH_NONE: none, or Modern UI is off) */
static int prompt_ctx_now(const App *a)
{
    if (!a->modern_ui) return PH_NONE;
    if (a->sync_dlg) return PH_SYNC;
    int c = prompt_dialog_ctx(a->rest.state, a->spd.state);
    if (c) return c;
    return shop_text_entry ? PH_SAGE : PH_NONE;
}
static int prompt_dev_now(const App *a)
{
    if (a->last_dev >= PD_KEYS) return a->last_dev;
    if (a->pad) return PD_PAD;
    return touch_visible(&a->touch) ? PD_TOUCH : PD_KEYS;
}
/* #152: the hint line, on the picture's lower edge (over the HUD panel, clear of every prompt's window) */
static void prompt_hint_draw(App *a)
{
    int ctx = prompt_ctx_now(a);
    if (!ctx || a->pic_w <= 0 || a->pic_h <= 0) return;
    const char *msg = prompt_hint(ctx, prompt_dev_now(a));
    if (!*msg) return;
    int s = a->pic_w / 320;
    if (s < 1) s = 1;
    if (s > 5) s = 5;
    int w = statekeys_text_width(msg, s);
    while (s > 1 && w + 8 * s > a->pic_w) w = statekeys_text_width(msg, --s);
    int x0 = a->pic_x + (a->pic_w - w) / 2, y0 = a->pic_y + a->pic_h * 41 / 50;
    SDL_Rect bar = { x0 - 4 * s, y0 - 3 * s, w + 8 * s, 13 * s };
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 200);
    SDL_RenderFillRect(a->ren, &bar);
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
    mv_text(a, x0, y0, s, msg, 255, 235, 120);
}
#endif
static void present_out(App *a, int sw, int sh, int dump)
{
    int dw = sw, dh = sh;
    int zoomed = a->zoom == ZOOM_CROP && a->zoomable;
    a->pres_pc = SDL_GetPerformanceCounter();
    a->pic_pend = 0;                         /* #155: whatever is in the texture is going out now */
    if (!a->square) video_display_size(a->video, &dw, &dh);
    {   /* the wide cavern frame (#126) is wider (and at the zoom-out levels taller) than its driver's screen: same pixel shape, more of them */
        int vw0, vh0;
        video_size(a->video, &vw0, &vh0);
        if (!a->square && sw != vw0 && vw0 > 0) dw = dw * sw / vw0;
        if (!a->square && sh != vh0 && vh0 > 0) dh = dh * sh / vh0;
    }
    /* #54: where the picture goes decides where the controls can; in a portrait
     * window the picture rides at the top once the overlay is up (the layout is
     * computed as if it were, so the first touch finds the controls in place) */
    {
        int ow = 0, oh = 0, x, y, w, h, cx, cy, cw, ch;
        if (a->touch.mode != TOUCH_OFF && SDL_GetRendererOutputSize(a->ren, &ow, &oh) == 0) {
            present_view(a->filter, ow, oh, sw, sh, dw, dh, 1, zoomed, &x, &y, &w, &h, &cx, &cy, &cw, &ch);
            touch_set_content(&a->touch, ow, oh, x, y, w, h);
        }
        present_set_portrait_top(touch_visible(&a->touch));
        present_set_zoom(zoomed);
        a->pic_w = a->pic_h = 0;
        if (prompt_ctx_now(a) && SDL_GetRendererOutputSize(a->ren, &ow, &oh) == 0) {   /* #152: where the hint goes */
            present_view(a->filter, ow, oh, sw, sh, dw, dh, touch_visible(&a->touch), zoomed, &x, &y, &w, &h, &cx, &cy, &cw, &ch);
            a->pic_x = x; a->pic_y = y; a->pic_w = w; a->pic_h = h;
        }
        touch_set_dialog(&a->touch, a->rest.state || a->spd.state || a->sync_dlg);
        touch_set_labels(&a->touch, touch_prompt_labels(a));
        /* Modern UI (#152, #145): the strip's digits and Y / N only while the game prompts for them, else - SPEED + */
        touch_set_modern(&a->touch, a->modern_ui);
        touch_set_controls(&a->touch, a->modern_ctl);                  /* #154 */
        touch_set_town(&a->touch, a->in_town);
        touch_set_keys(&a->touch, touch_prompt_keys(a));
        touch_set_speed(&a->touch, SPEED_DIGIT(a->speed));
        touch_set_zoom_lit(&a->touch, a->zoom != ZOOM_NORMAL);
    }
    if (present_render(a->ren, a->tex, sw, sh, dw, dh, a->filter) != 0)
        fprintf(stderr, "[video] present: %s\n", SDL_GetError());
    osd_draw(a);
    prompt_hint_draw(a);                     /* #152: which control answers the prompt that is up */
    mv_draw(a);                              /* the M-key map viewer / the town note */
    if (!a->mv_open) touch_draw(&a->touch, a->ren);   /* #54: over the frame, after the filter (the map viewer has the screen) */
#ifdef ZEL_MENU
    if (menu_ui_open(&a->menu)) menu_ui_draw(&a->menu, &a->menu_host, a->ren);   /* #139: the menu owns the screen and the fingers */
#endif
#ifndef __EMSCRIPTEN__
    if (dump) present_dump(a);               /* a held picture is the same picture: the dump keeps one file per picture */
#else
    (void)dump;
#endif
    {
        const double t0 = lat_now();
        SDL_RenderPresent(a->ren);
        const double t1 = lat_now();
        const char kind = pres_kind ? pres_kind : lat_held ? 'H' : 'F';
        pres_kind = 0;
        /* #161: the frame the picture went out in (0 without the frame clock), so a log shows refreshes, not only ms */
        if (lat_f) lat_log("P %c %.3f f=%u", lat_held ? 'H' : 'F', t1 - t0, a->fc_no);
        /* --smooth-log, smooth on or off: one SM V line per picture (its kind: F a step's, I a slide's, H held, 1 / 2 the
         * split's parts), its frame and the frame's time, and the slide's world and hero offsets */
        if (a->smlog) fprintf(stderr, "SM V %.3f %u %c %d %d %d %d %.3f %.3f\n", t0, a->fc_no, kind, a->sm_ofs.wx, a->sm_ofs.wy,
                              a->sm_ofs.hx, a->sm_ofs.hy, a->fc_ts, t1 - t0);
#ifndef __EMSCRIPTEN__
        if (fc_active(a)) fclock_presented(t0, t1, a->fc_no);
#endif
        a->fc_fresh = 0;
    }
}

#ifndef __EMSCRIPTEN__
/* Test hook: ZEL_PRESENT_DUMP=dir writes every picture that is presented (the window's own
 * pixels, after the filter and the OSD) to dir/pNNNNN_<ms since the first>.png, so a
 * recording shows what smooth scrolling (#127) really put on screen, between steps too. */
static void present_dump(App *a)
{
    static const char *dir; static int init;
    static Uint64 t0; static unsigned n;
    if (!init) { init = 1; dir = getenv("ZEL_PRESENT_DUMP"); }
    if (!dir || !*dir) return;
    int ow = 0, oh = 0;
    if (SDL_GetRendererOutputSize(a->ren, &ow, &oh) != 0 || ow <= 0) return;
    uint8_t *px = malloc((size_t)ow * oh * 3);
    if (!px) return;
    if (SDL_RenderReadPixels(a->ren, NULL, SDL_PIXELFORMAT_RGB24, px, ow * 3) == 0) {
        Uint64 now = SDL_GetPerformanceCounter();
        if (!n) t0 = now;
        char path[1100];
        snprintf(path, sizeof path, "%s/p%05u_%06u.png", dir, n++, (unsigned)((now - t0) * 1000 / SDL_GetPerformanceFrequency()));
        png_write_rgb(path, px, ow, oh);
    }
    free(px);
}
#endif

static void pad_open(App *a, int which)
{
    if (a->pad || !SDL_IsGameController(which)) return;
    a->pad = SDL_GameControllerOpen(which);
    if (a->pad) fprintf(stderr, "[input] controller: %s\n", SDL_GameControllerName(a->pad));
}

static void pad_closed(App *a, SDL_JoystickID id)
{
    if (!a->pad) return;
    SDL_Joystick *j = SDL_GameControllerGetJoystick(a->pad);
    if (j && SDL_JoystickInstanceID(j) == id) { SDL_GameControllerClose(a->pad); a->pad = NULL; }
}

/* resume from a pause (Esc / Enter / the touch Items button), closing the menu if it is up */
static void resume_now(App *a)
{
#ifdef ZEL_MENU
    menu_ui_hide(&a->menu);
#endif
    a->paused = 0;
    title_apply(a);
}

#ifdef ZEL_MENU
/* ------------------------------------------------------- the in-game menu (#139) */
/* menu.c owns the pages and the navigation, menu_sdl.c the drawing and the events; this is the
 * binding to the port's own state.  Every setter below is the one the hotkey calls (filter_set
 * for F3, zoom_set for Z, smooth_set for T, wide_toggle for W, toggle_fullscreen for F11,
 * music_set / sfx_set for F1 / F2, speed_apply for the F9 dialog), so a change applies live and
 * reaches zeliard.ini the same way (written at exit; the web page, which has no menu, writes at
 * once).  Save / load queue the same statekeys requests as Ctrl / Alt + digit and run when the
 * game resumes, at the end of the frame, like the keys. */
static void speed_apply(App *a, int ff33);

static const char *const MENU_ZOOM_WIDE[4] = { "Normal", "Cropped", "Zoom-out 1", "Zoom-out 2" };
static const char *const MENU_SMOOTH[SMOOTH_MODES] = { "Off", "Camera", "Full", "Soft", "Hybrid" };
static const char *const MENU_SPLIT[SPLIT_MODES] = { "Off", "Sprites", "Wipe" };
static const char *const MENU_VIDEO[VID_COUNT] = { "MCGA / VGA", "CGA", "CGA 2-colour", "EGA", "Hercules", "Tandy" };
static const char *const MENU_AUDIO[3] = { "AdLib", "PC speaker", "Tandy" };
static const char *const MENU_TOUCH[3] = { "Auto", "On", "Off" };
static const char *const MENU_HEIGHT[5] = { "Lowest", "Low", "Middle", "High", "Highest" };   /* #157 touch.height */
static const char *const MENU_PILLS[2] = { "Top", "Bottom" };                                  /* #160 touch.pills */

/* #139 step 2: portrait or landscape.  Android turns the screen (ZeliardActivity,
 * through platform.c); a desktop window has no orientation, so it is turned
 * instead (width and height swapped), which is how the phone layouts are tried
 * on a desktop with --menu-layout mobile. */
static void orientation_set(App *a, int landscape)
{
    a->landscape = landscape != 0;
    if (platform_has_orientation()) { platform_set_orientation(a->landscape); return; }
#ifndef __EMSCRIPTEN__
    int w = 0, h = 0;
    if (!a->win || a->fullscreen) return;
    SDL_GetWindowSize(a->win, &w, &h);
    if ((w > h) != a->landscape && w != h) SDL_SetWindowSize(a->win, h, w);
#endif
}

static int menu_wide_zoom(const App *a) { return a->wide && a->video == VID_MCGA; }

/* a slot file's time, or 0 when there is none */
static int menu_slot_time(const App *a, int slot, char *out, size_t n)
{
    char path[1100];
    struct stat st;
    if (!a->sk.dir_ok || statekeys_path(&a->sk, slot, path, sizeof path) != 0 || stat(path, &st) != 0) return 0;
    if (out && n) {
        time_t t = st.st_mtime;
        struct tm *tm = localtime(&t);
        if (tm) strftime(out, n, "%d %b %H:%M", tm); else snprintf(out, n, "saved");
    }
    return 1;
}

static int mh_get(void *ctx, int id, int arg)
{
    App *a = ctx;
    (void)arg;
    switch (id) {
    case MI_FILTER:        return a->filter;
    case MI_VIDEO:         return a->video_next >= 0 ? a->video_next : a->video;
    case MI_ASPECT:        return a->square;
    case MI_ZOOM:          return menu_wide_zoom(a) ? (a->zoom & 3) : a->zoom == ZOOM_CROP;
    case MI_WIDE:          return a->wide;
    case MI_SMOOTH:        return a->smooth;
    case MI_SPLIT:         return a->split;
    case MI_SMOOTH_LOCK:   return a->smooth_lock;
    case MI_FIX_FEATHER:   return a->fix_feather;
    case MI_FAST_TALK:     return a->fast_talk;
    case MI_MODERN_UI:     return a->modern_ui;
    case MI_MODERN_CTL:    return a->modern_ctl;
    case MI_SPEED_STRIP:   return a->touch.speed_strip;
    case MI_FULLSCREEN:    return a->fullscreen;
    case MI_MUSIC:         return music_on;
    case MI_SFX:           return sfx_on;
    case MI_AUDIO_DEV:     return a->audio_next >= 0 ? a->audio_next : a->audio_cur;
    case MI_SPEED:         return SPEED_DIGIT(a->speed);             /* the F9 digit: 9 fastest (FF33 1), 0 slowest (FF33 10) */
    case MI_TOUCH_MODE:    return a->touch.mode;
    case MI_TOUCH_SIZE:    return a->touch.size;
    case MI_TOUCH_OPACITY: return a->touch.opacity;
    case MI_TOUCH_HEIGHT:  return a->touch.height;
    case MI_TOUCH_PILLS:   return a->touch.pills;
    case MI_TOUCH_HAPTICS: return a->haptics;
    case MI_ORIENTATION:   return a->landscape;
    case MI_LEG_HIDE:      return a->legend_hide;
    case MI_SAVE_SLOT:     return menu_slot_time(a, arg, NULL, 0) != 0;   /* #163: the quick save would overwrite: confirm first */
    default:               return 0;
    }
}

static void mh_set(void *ctx, int id, int arg, int v)
{
    App *a = ctx;
    (void)arg;
    switch (id) {
    case MI_FILTER:     filter_set(a, v); break;
    case MI_ZOOM:       zoom_set(a, menu_wide_zoom(a) ? v : (v ? ZOOM_CROP : ZOOM_NORMAL)); break;
    case MI_WIDE:       if ((v != 0) != (a->wide != 0)) wide_toggle(a); break;
    case MI_SMOOTH:     smooth_set(a, v); break;
    case MI_SPLIT:      split_set(a, v); break;
    case MI_SMOOTH_LOCK: smooth_lock_set(a, v); break;
    case MI_FIX_FEATHER: fix_feather_set(a, v); break;
    case MI_FAST_TALK:  fast_talk_set(a, v); break;
    case MI_MODERN_UI:  modern_ui_set(a, v); break;
    case MI_MODERN_CTL: modern_ctl_set(a, v); break;
    case MI_SPEED_STRIP: touch_set_speed_strip(&a->touch, v); a->touch_cfg = 1; break;
    case MI_FULLSCREEN: if ((v != 0) != (a->fullscreen != 0)) toggle_fullscreen(a); break;
    case MI_ASPECT:     aspect_set(a, v); break;
    case MI_VIDEO:      a->video_next = v == a->video ? -1 : v;            /* the driver is chosen at start-up */
                        statekeys_osd(&a->sk, "VIDEO: %s AT NEXT START", video_mode_name(v)); break;
    case MI_MUSIC:      music_set(a, v); break;
    case MI_SFX:        sfx_set(a, v); break;
    case MI_AUDIO_DEV:  a->audio_next = v == a->audio_cur ? -1 : v; break;
    case MI_SPEED:      speed_apply(a, 10 - v); break;
    case MI_TOUCH_MODE: touch_set_mode(&a->touch, v); a->touch_cfg = 1; break;
    case MI_TOUCH_SIZE: touch_set_size(&a->touch, v); a->touch_cfg = 1; break;
    case MI_TOUCH_OPACITY: touch_set_opacity(&a->touch, v); a->touch_cfg = 1; break;
    case MI_TOUCH_HEIGHT: touch_set_height(&a->touch, v); a->touch_cfg = 1; break;   /* #157 */
    case MI_TOUCH_PILLS: touch_set_pills(&a->touch, v); a->touch_cfg = 1; break;     /* #160 */
    case MI_TOUCH_HAPTICS: a->haptics = v != 0; a->touch_cfg = 1; if (a->haptics) platform_haptic_tick(); break;
    case MI_ORIENTATION: orientation_set(a, v); a->touch_cfg = 1; break;
    case MI_LEG_HIDE:   a->legend_hide = v != 0; a->legend_dirty = 1; PREFS_CHANGED(a); break;   /* #149 */
    default: break;
    }
}

static int mh_count(void *ctx, int id)
{
    App *a = ctx;
    switch (id) {
    case MI_FILTER:    return FILTER_COUNT;
    case MI_VIDEO:     return VID_COUNT;
    case MI_ZOOM:      return menu_wide_zoom(a) ? ZOOM_LEVELS : 2;
    case MI_SMOOTH:    return SMOOTH_MODES;
    case MI_SPLIT:     return SPLIT_MODES;
    case MI_AUDIO_DEV: return 3;
    default:           return 0;
    }
}

static void mh_text(void *ctx, int id, int arg, int v, char *out, size_t n)
{
    App *a = ctx;
    switch (id) {
    case MI_FILTER: {
        snprintf(out, n, "%s", present_filter_name(v));
        if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
        break;
    }
    case MI_VIDEO:      snprintf(out, n, "%s%s", v >= 0 && v < VID_COUNT ? MENU_VIDEO[v] : "?", v != a->video ? " (next start)" : ""); break;
    case MI_ASPECT:     snprintf(out, n, "%s", v ? "1:1 square" : "4:3"); break;
    case MI_ZOOM:       snprintf(out, n, "%s", menu_wide_zoom(a) ? MENU_ZOOM_WIDE[v & 3] : v ? "Cropped" : "Off"); break;
    case MI_SMOOTH:     snprintf(out, n, "%s", MENU_SMOOTH[v >= 0 && v < SMOOTH_MODES ? v : 0]); break;
    case MI_SPLIT:      snprintf(out, n, "%s", MENU_SPLIT[v >= 0 && v < SPLIT_MODES ? v : 0]); break;
    case MI_SMOOTH_LOCK: {  /* #161: the steps a second the game runs at, locked and not (speed 6 on 120 Hz: 15.0, +1.4 %) */
        double step = a->frame_ms, ref = a->smooth_lock || a->smooth ? fclock_period() : a->disp_ms;
        if (ref <= 0) ref = 1000.0 / 60;
        double lr = smooth_lock_rate(step, ref), fr = step > 0 ? 1000.0 / step : 0;
        if (v) snprintf(out, n, "On, %.1f/s (%+.1f%%)", lr, fr > 0 ? (lr / fr - 1) * 100 : 0);
        else snprintf(out, n, "Off (%.1f/s)", fr);
        break;
    }
    case MI_AUDIO_DEV:  snprintf(out, n, "%s%s", v >= 0 && v < 3 ? MENU_AUDIO[v] : "?", v != a->audio_cur ? " (next start)" : ""); break;
    case MI_SPEED:      snprintf(out, n, "%d%s", v, v == SPEED_DIGIT(SPEED_PLAYER_DEFAULT) ? " (default)" : ""); break;
    case MI_TOUCH_MODE: snprintf(out, n, "%s", MENU_TOUCH[v >= 0 && v < 3 ? v : 0]); break;
    case MI_TOUCH_SIZE: case MI_TOUCH_OPACITY: snprintf(out, n, "%d%%", v); break;
    case MI_TOUCH_HEIGHT: snprintf(out, n, "%s", MENU_HEIGHT[v >= 0 && v < 5 ? v : 2]); break;
    case MI_TOUCH_PILLS: snprintf(out, n, "%s", MENU_PILLS[v == 1]); break;
    case MI_ORIENTATION: snprintf(out, n, "%s", v ? "Landscape" : "Portrait"); break;
    case MI_SAVE_SLOT: case MI_LOAD_SLOT:
        if (!menu_slot_time(a, arg, out, n)) snprintf(out, n, "empty");
        break;
    case MI_MAP:        if (a->scene != 1) snprintf(out, n, "%s", "caverns only"); break;
    default: break;
    }
}

static int mh_enabled(void *ctx, int id, int arg)
{
    App *a = ctx;
    switch (id) {
    case MI_SAVE_SLOT: return a->menu_g && a->sk.dir_ok && !statekeys_blocked(&a->sh);
    case MI_LOAD_SLOT: return a->menu_g && a->sk.dir_ok && !statekeys_blocked(&a->sh) && menu_slot_time(a, arg, NULL, 0);
    case MI_MAP:       return a->menu_g && a->scene == 1;
    case MI_WIDE:      return a->video == VID_MCGA;
#ifdef __EMSCRIPTEN__
    case MI_SPLIT:     return 0;               /* the web build has no display-refresh present yet (#143) */
    case MI_SMOOTH_LOCK: return 0;             /* #161: the native frame clock's; the web's frames already pace smooth */
#endif
    default:           return 1;
    }
}

static int mh_act(void *ctx, int id, int arg)
{
    App *a = ctx;
    switch (id) {
    /* #163: an action that leaves the menu forgets its place (the next Esc / Back opens on Resume),
     * except the map: closing the map and pressing Back again comes back to where it was */
    case MI_SAVE_SLOT: statekeys_request(&a->sk, &a->sh, STATE_REQ_SAVE, arg); return MENU_ACT_CLOSE;
    case MI_LOAD_SLOT: statekeys_request(&a->sk, &a->sh, STATE_REQ_LOAD, arg); return MENU_ACT_CLOSE;
    case MI_MAP:       a->paused = 0; mv_toggle(a, a->menu_g); return MENU_ACT_KEEP;
    case MI_QUIT:      a->quit = 1; return MENU_ACT_CLOSE;
    case MI_RESTORE:   a->restore_req = 1; return MENU_ACT_CLOSE;   /* #154: F7 without a keyboard; the dialog opens at the next step */
    default:           return MENU_ACT_STAY;
    }
}

/* #149: the legend's pages.  Loaded from the game files on first use, rebuilt from a copy of
 * the player's record (legend_page_of: the engine is never touched) each time the legend is
 * opened or its spoiler option changes.  Presentation only: nothing here runs unless the
 * player opens the menu, which --trace / --script / --headless never do. */
static int legend_info(App *a, int pg, int i, char *label, size_t ln, char *value, size_t vn)
{
    if (!a->legend) {
        a->legend = calloc(1, sizeof *a->legend);
        if (!a->legend) return 0;
        if (legend_load(a->legend, a->sh.dir)) fprintf(stderr, "[legend] could not read %s\n", a->legend->d.missing);
        a->legend_dirty = 1;
    }
    if (a->legend_dirty) {
        static uint8_t page[256];
        const Game *g = NULL;                            /* a game is on once its record has been loaded */
        for (int k = 0; k < 256 && !g; k++) if (a->sh.g.page[k]) g = &a->sh.g;
        legend_page_of(a->legend, g, page);
        legend_build(a->legend, g ? page : NULL, a->legend_hide);
        a->legend_dirty = 0;
    }
    const LegendLine *l = legend_get(a->legend, pg, i);
    if (!l) return 0;
    snprintf(label, ln, "%s", l->label);
    snprintf(value, vn, "%s", l->value);
    return l->kind;
}

/* the Controls page on the desktop: every action and its keys, from the live binding table */
static int mh_info(void *ctx, int id, int i, char *label, size_t ln, char *value, size_t vn)
{
    static const struct { const char *label; int act; } K[] = {
        { "Walk left / right", -2 }, { "Jump, climb, door", ACT_UP }, { "Jump (Modern controls)", ACT_JUMP }, { "Crouch, climb down", ACT_DOWN },
        { "Sword", ACT_SWORD }, { "Magic", ACT_MAGIC }, { "Status screen", ACT_MENU }, { "Menu (pause)", ACT_PAUSE },
        { "Combo attack (hold)", ACT_COMBO }, { "Auto-fire (hold)", ACT_AUTOFIRE }, { "Fast-forward (hold)", ACT_TURBO },
        { "Map", ACT_MAP }, { "Legend", ACT_LEGEND }, { "Display filter", ACT_FILTER }, { "Zoom", ACT_ZOOM }, { "Widescreen", ACT_WIDE },
        { "Smooth scrolling", ACT_SMOOTH }, { "Fullscreen", ACT_FULLSCREEN }, { "Music on / off", ACT_MUSIC },
        { "Sound effects", ACT_SFX }, { "Quick save", ACT_QUICKSAVE }, { "Quick load", ACT_QUICKLOAD },
        { "Save slot 1-9", -3 }, { "Load slot 1-9", -4 }, { "Restore game", ACT_RESTORE }, { "Speed", ACT_SPEED },
        { "Screenshot", ACT_SCREENSHOT },
    };
    App *a = ctx;
    if (id >= MI_LEG_ITEMS && id <= MI_LEG_ENEMIES) return legend_info(a, id - MI_LEG_ITEMS, i, label, ln, value, vn);
    if (id != MI_KEYS || i < 0 || i >= (int)(sizeof K / sizeof K[0])) return 0;
    snprintf(label, ln, "%s", K[i].label);
    char l[64], r[64];
    switch (K[i].act) {
    case -2: input_describe(&a->in, ACT_LEFT, 0, l, sizeof l); input_describe(&a->in, ACT_RIGHT, 0, r, sizeof r);
             snprintf(value, vn, "%s / %s", l, r); break;
    case -3: input_describe(&a->in, ACT_SAVE1, 0, l, sizeof l); snprintf(value, vn, "%s .. 9", l); break;
    case -4: input_describe(&a->in, ACT_LOAD1, 0, l, sizeof l); snprintf(value, vn, "%s .. 9", l); break;
    default: input_describe(&a->in, K[i].act, 0, value, vn); break;
    }
    if (!value[0]) snprintf(value, vn, "(none)");
    return 1;
}

static void menu_setup(App *a)
{
    menu_ui_init(&a->menu, a->menu_layout);
    MenuHost h = { a, mh_get, mh_set, mh_act, mh_count, mh_text, mh_enabled, mh_info };
    a->menu_host = h;
}

/* Esc / Back / pad Start: open the menu (= pause), or close it (= resume).  #163: closing it
 * remembers its page and row (menu_ui_hide parks it), so the next Esc / Back reopens right there */
static void menu_toggle(App *a)
{
    if (a->paused) { menu_ui_hide(&a->menu); a->paused = 0; }
    else {
        a->paused = 1; touch_release(&a->touch);
        a->menu.m.show = (a->menu.m.show & ~MENU_SHOW_MODERN) | (a->modern_ui ? MENU_SHOW_MODERN : 0);   /* #152: Modern UI's rows */
        a->legend_dirty = 1;                             /* #149: the record may have moved on since */
        menu_ui_show(&a->menu, &a->menu_host);
    }
    title_apply(a);
}

/* #149: L (or the menu's Legend row): the menu, paused, open on the legend; L again closes it */
static void legend_toggle(App *a)
{
    int pg = menu_ui_open(&a->menu) ? menu_page(&a->menu.m) : -1;
    if (pg >= MP_LEGEND && pg <= MP_LEG_ENEMIES) { resume_now(a); return; }
    a->paused = 1; touch_release(&a->touch);
    a->menu.m.show = (a->menu.m.show & ~MENU_SHOW_MODERN) | (a->modern_ui ? MENU_SHOW_MODERN : 0);
    a->legend_dirty = 1;
    menu_ui_show_page(&a->menu, &a->menu_host, MP_LEGEND);
    title_apply(a);
}

/* An event while the menu is up; returns 1 when the menu took it. */
static int menu_event(App *a, Game *g, const SDL_Event *e)
{
    a->menu_g = g;
    if (!menu_ui_open(&a->menu)) return 0;
    if (e->type == SDL_KEYDOWN && !(e->key.keysym.sym == SDLK_ESCAPE || e->key.keysym.sym == SDLK_AC_BACK)
        && input_event_match(&a->in, ACT_PAUSE, &e->key) && !e->key.repeat) {
        menu_toggle(a);                                  /* a rebound pause key closes it too */
        return 1;
    }
    if (e->type == SDL_CONTROLLERBUTTONDOWN && e->cbutton.button != SDL_CONTROLLER_BUTTON_START
        && input_pad_event_match(&a->in, ACT_PAUSE, e->cbutton.button)) {
        menu_toggle(a);                                  /* #154: the button that opened it (Back / View under Modern controls) closes it */
        return 1;
    }
    int r = menu_ui_event(&a->menu, &a->menu_host, e, a->win, a->ren);
    if (r < 0) return 0;
    if (r == MR_CLOSE) {                                 /* Resume, or an action that resumes (save, load, map, quit) */
        if (!a->mv_open) a->paused = 0;
        title_apply(a);
    }
    return 1;
}
#endif

/* One event pump for both engines.  Returns with a->quit set if the window was
 * closed or the pause screen was answered "quit". */
static void pump_events(App *a, Game *g)
{
    SDL_Event e;
#ifdef __EMSCRIPTEN__
    {   int fs = web_fs_state();            /* the page entered / left fullscreen (any route: F, F11, Esc) */
        if (fs >= 0 && fs != a->fullscreen) { a->fullscreen = fs; PREFS_CHANGED(a); }
    }
    if (a->win) {                           /* #137: the backing store follows the canvas's displayed size */
        int bw = web_backing_w(), bh = web_backing_h(), ww = 0, wh = 0;
        SDL_GetWindowSize(a->win, &ww, &wh);
        if (bw > 0 && bh > 0 && (bw != ww || bh != wh)) SDL_SetWindowSize(a->win, bw, bh);
    }
#endif
    while (SDL_PollEvent(&e)) {
#ifdef ZEL_MENU
        if (menu_event(a, g, &e)) continue;              /* #139: the menu is up and took it */
#endif
        switch (e.type) {
        case SDL_QUIT: a->quit = 1; break;
#ifdef __ANDROID__
        /* Android lifecycle.  SDL blocks the next pump once DIDENTERBACKGROUND
         * has been delivered, so the save is queued here and the frame is let
         * finish (frame_wait, bg_flush): state_frame_done runs it at the true
         * frame end, before we block.  Pause only; the engine is not touched. */
        case SDL_APP_WILLENTERBACKGROUND:
            if (!a->paused) { a->paused = 1; a->bg_paused = 1; }
            break;
        case SDL_APP_DIDENTERBACKGROUND:
            if (g) statekeys_request(&a->sk, &a->sh, STATE_REQ_SAVE, -1);
            a->bg_flush = 1;
            break;
        case SDL_APP_DIDENTERFOREGROUND:
            if (a->bg_paused) { a->bg_paused = 0; a->paused = 0; }
            break;
#endif
        case SDL_CONTROLLERDEVICEADDED:
            if (!a->pad) {
                pad_open(a, e.cdevice.which);
                /* #139: a controller connected: in auto the on-screen controls make way (a touch brings them back) */
                if (a->pad && a->touch.mode == TOUCH_AUTO && touch_visible(&a->touch)) {
                    touch_note_other_input(&a->touch);
                    statekeys_osd(&a->sk, "CONTROLLER: TOUCH CONTROLS HIDDEN");
                }
            }
            break;
        case SDL_RENDER_TARGETS_RESET: case SDL_RENDER_DEVICE_RESET:
            touch_invalidate(&a->touch);       /* the cached controls texture lost its pixels */
            break;
        case SDL_CONTROLLERDEVICEREMOVED: pad_closed(a, e.cdevice.which); break;
        case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
            if (e.type == SDL_FINGERDOWN) a->last_dev = PD_TOUCH;
            int ow = 0, oh = 0;
            if (SDL_GetRendererOutputSize(a->ren, &ow, &oh) != 0) break;
            if (a->mv_open) { mv_finger(a, &e.tfinger, ow, oh); break; }   /* #142: the map viewer takes the fingers */
            touch_handle_sdl(&a->touch, &e, ow, oh);
            break;
        }
        case SDL_MOUSEWHEEL:                     /* #142: the wheel zooms the map viewer round the pointer */
            if (a->mv_open && e.wheel.which != SDL_TOUCH_MOUSEID && e.wheel.y) {
                int mx = 0, my = 0;
                SDL_GetMouseState(&mx, &my);
                int ww = 0, wh = 0, ow = 0, oh = 0;
                SDL_GetWindowSize(a->win, &ww, &wh);
                if (SDL_GetRendererOutputSize(a->ren, &ow, &oh) == 0 && ww > 0 && wh > 0) { mx = mx * ow / ww; my = my * oh / wh; }
                mv_zoom_step_at(a, e.wheel.y > 0 ? 1 : -1, mx, my);
            }
            break;
        case SDL_MOUSEMOTION:                    /* ...and a left-button drag pans it */
            if (a->mv_open && e.motion.which != SDL_TOUCH_MOUSEID && (e.motion.state & SDL_BUTTON_LMASK)) {
                int ww = 0, wh = 0, ow = 0, oh = 0;
                SDL_GetWindowSize(a->win, &ww, &wh);
                if (SDL_GetRendererOutputSize(a->ren, &ow, &oh) == 0 && ww > 0 && wh > 0)
                    mv_drag(a, e.motion.xrel * ow / ww, e.motion.yrel * oh / wh);
            }
            break;
        case SDL_CONTROLLERAXISMOTION:
            if (e.caxis.value > 16000 || e.caxis.value < -16000) a->last_dev = PD_PAD;
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            touch_note_other_input(&a->touch);
            a->last_dev = PD_PAD;
            a->any_press = 1;                        /* #154: a cutscene's act skip */
            if (a->modern_ui && !a->mv_open && !input_pad_event_match(&a->in, ACT_PAUSE, e.cbutton.button)) {
                int b = e.cbutton.button, pin = PI_NONE;
                if (a->rest.state || a->spd.state || a->sync_dlg) {    /* #152: a dialog: A / sword = OK, B / magic = BACK, the d-pad moves */
                    if (b == SDL_CONTROLLER_BUTTON_A || input_pad_event_match(&a->in, ACT_SWORD, b)) pin = PI_OK;
                    else if (b == SDL_CONTROLLER_BUTTON_B || input_pad_event_match(&a->in, ACT_MAGIC, b)) pin = PI_BACK;
                    else if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) pin = PI_UP;
                    else if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) pin = PI_DOWN;
                    else if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) pin = PI_LEFT;
                    else if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) pin = PI_RIGHT;
                    if (pin && a->rest_qn < 16) a->rest_q[a->rest_qn++] = REST_Q_PI | pin;
                    break;
                }
                if (shop_text_entry && b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) { sage_new_name(a); break; }   /* #152: LB = NEW */
            }
            if (a->mv_open && input_pad_event_match(&a->in, ACT_PAUSE, e.cbutton.button)) mv_close(a);
#ifdef ZEL_MENU
            else if (input_pad_event_match(&a->in, ACT_PAUSE, e.cbutton.button)) a->esc_edge = 1;   /* Start: the menu (#139) */
#else
            else if (input_pad_event_match(&a->in, ACT_PAUSE, e.cbutton.button)) { a->paused = !a->paused; title_apply(a); }
#endif
            break;
        case SDL_KEYDOWN:
            if (!e.key.repeat) lat_log("K %d 1", (int)e.key.keysym.sym);
#ifdef __ANDROID__
            if (e.key.keysym.sym == SDLK_AC_BACK) { if (a->mv_open) mv_close(a); else a->esc_edge = 1; break; }   /* Back = pause, not quit; closes the map */
#endif
            touch_note_other_input(&a->touch);       /* #54: keyboard use hides the overlay */
            a->last_dev = PD_KEYS;
            /* the F7 dialog owns the keyboard while it is up */
            if (a->rest.state || a->spd.state || a->sync_dlg) {
                if (!e.key.repeat && a->rest_qn < 16) a->rest_q[a->rest_qn++] = (int)e.key.keysym.sym;
                break;
            }
            if (a->mv_open && mv_key(a, &e.key)) break;
            if (input_event_match(&a->in, ACT_MAP, &e.key)) { if (!e.key.repeat) mv_toggle(a, g); break; }
#ifdef ZEL_MENU
            if (!shop_text_entry && input_event_match(&a->in, ACT_LEGEND, &e.key)) { if (!e.key.repeat) legend_toggle(a); break; }   /* #149 */
#endif
            if (input_event_match(&a->in, ACT_RESTORE, &e.key)) { if (!e.key.repeat) a->restore_req = 1; }
            if (input_event_match(&a->in, ACT_SPEED, &e.key)) { if (!e.key.repeat) a->speed_req = 1; }   /* no break: Backspace still reaches a shop's name box below */
            /* #42: every hotkey is looked up in the one binding table
             * (input.c); the defaults are the keys this used to hard-code.
             * Esc used to quit outright, with no confirmation -- one reflex
             * keypress and the session was gone, which is neither what the
             * original does nor what anyone expects.  What it *should* do
             * differs by screen, so record the press and let the caller say:
             * the engines pause, a cutscene skips. */
            if (input_event_match(&a->in, ACT_PAUSE, &e.key)) a->esc_edge = 1;
            else if (e.key.keysym.sym == SDLK_q) { if (a->paused) a->quit = 1; }
            else if (input_event_match(&a->in, ACT_FULLSCREEN, &e.key)) toggle_fullscreen(a);
            /* the filter key cycles the display filter: integer -> sharp-bilinear -> smooth -> scanlines -> soft-scanlines -> crt -> crt-curved */
            else if (input_event_match(&a->in, ACT_FILTER, &e.key)) filter_set(a, a->filter + 1);
            else if (input_event_match(&a->in, ACT_ZOOM, &e.key)) {
                if (!e.key.repeat) zoom_key(a);
            }
            else if (input_event_match(&a->in, ACT_SMOOTH, &e.key)) {
                if (!e.key.repeat) smooth_set(a, smooth_mode_next(a->smooth));      /* off -> camera -> full -> soft -> off (#138) */
            }
            else if (input_event_match(&a->in, ACT_WIDE, &e.key)) {
                if (!e.key.repeat) wide_toggle(a);
            }
            else if (input_event_match(&a->in, ACT_MENU, &e.key)) {
                if (e.key.keysym.mod & KMOD_ALT) toggle_fullscreen(a);   /* Alt+Enter */
                else if (a->paused) resume_now(a);
            }
            else if (input_event_match(&a->in, ACT_SCREENSHOT, &e.key)) { if (a->shot_path && g) dump_png(a, g); }
            /* #52 step 2: realtime save states, the same keys as the wasm
             * builds.  Ctrl+. quick-saves and Ctrl+\ quick-loads; Ctrl+1..9
             * saves to a numbered slot and Alt+1..9 loads one.  The combo is
             * remembered so the same Ctrl/Alt does not also swing the sword or
             * cast the spell this frame.  `g` is NULL in a cutscene, where there
             * is no engine state to save yet. */
            else if (g && input_event_match(&a->in, ACT_QUICKSAVE, &e.key)) {
                statekeys_request(&a->sk, &a->sh, STATE_REQ_SAVE, -1); a->sk_combo = 1;
            }
            else if (g && input_event_match(&a->in, ACT_QUICKLOAD, &e.key)) {
                statekeys_request(&a->sk, &a->sh, STATE_REQ_LOAD, -1); a->sk_combo = 1;
            }
            else if (g) {
                for (int n = 0; n < 9; n++) {
                    if (input_event_match(&a->in, ACT_SAVE1 + n, &e.key)) {
                        statekeys_request(&a->sk, &a->sh, STATE_REQ_SAVE, n + 1); a->sk_combo = 1; break;
                    }
                    if (input_event_match(&a->in, ACT_LOAD1 + n, &e.key)) {
                        statekeys_request(&a->sk, &a->sh, STATE_REQ_LOAD, n + 1); a->sk_combo = 1; break;
                    }
                }
            }
            {   /* FF29 (STICK 04D0): upper-case letters, digits, Backspace, Enter */
                SDL_Keycode k = e.key.keysym.sym;
                uint8_t c = 0;
                if (k >= SDLK_a && k <= SDLK_z) c = (uint8_t)('A' + (k - SDLK_a));
                else if (k >= SDLK_0 && k <= SDLK_9) c = (uint8_t)('0' + (k - SDLK_0));
                else if (k == SDLK_BACKSPACE) c = 0x08;
                else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) c = 0x0D;
                if (c && !a->sk_combo) a->sh.town.last_ascii = c;   /* not the slot digit */
            }
            break;
        default: break;
        }
    }
    /* #54: the touch overlay's one-shot controls go down the keyboard's paths */
    TouchEvent te;
    int tdirs = touch_dirs(&a->touch);
    while (touch_next_event(&a->touch, &te)) {
        a->any_press = 1;                                         /* #154: any control or a tap skips a cutscene's act */
        if (a->rest.state || a->spd.state || a->sync_dlg) {      /* the F7 / F9 / sync dialogs take touch as keys */
            int sym = 0;
            switch (te.kind) {
            case TEV_ESC:   sym = SDLK_ESCAPE; break;
            case TEV_MENU:  if (a->touch.style == TST_MODERN) sym = SDLK_ESCAPE; break;   /* #154: no ESC pill: the gear cancels */
            case TEV_ITEMS: sym = SDLK_RETURN; break;     /* Modern UI: Enter is OK (prompt_pin) */
            case TEV_QSAVE: case TEV_QLOAD: break;
            case TEV_CHAR:  sym = (te.ch >= 'A' && te.ch <= 'Z') ? te.ch + 32 : te.ch; break;
            case TEV_TAP: {
                int fx, fy;
                if (touch_to_frame(&a->touch.L, te.x, te.y, 320, 200, &fx, &fy)) sym = REST_Q_TAP | (fy << 10) | fx;
                break;
            }
            default: break;
            }
            if (sym && a->rest_qn < 16) a->rest_q[a->rest_qn++] = sym;
            continue;
        }
        switch (te.kind) {
        case TEV_ESC:   if (a->mv_open) mv_close(a); else a->esc_edge = 1; break;
        case TEV_MENU:  if (a->mv_open) mv_close(a); if (!a->paused) a->esc_edge = 1; break;   /* the gear: Back's menu (a cutscene: skip, as Esc) */
        case TEV_MAP:   mv_toggle(a, g); break;
        case TEV_SPEED: if (g) a->speed_req = 1; break;
        case TEV_SPEED_DN: speed_step(a, -1); break;
        case TEV_SPEED_UP: speed_step(a, +1); break;
        case TEV_ZOOM:  zoom_key(a); break;
        case TEV_ITEMS: if (a->paused) resume_now(a); break;
        case TEV_QSAVE: if (g) { statekeys_request(&a->sk, &a->sh, STATE_REQ_SAVE, -1); } break;
        case TEV_QLOAD: if (g) { statekeys_request(&a->sk, &a->sh, STATE_REQ_LOAD, -1); } break;
        case TEV_CHAR:  a->sh.town.last_ascii = (uint8_t)te.ch; break;
        case TEV_NEWNAME: if (a->modern_ui && shop_text_entry) sage_new_name(a); break;   /* #152 */
        default: break;
        }
    }
    if (a->rest.state || a->spd.state || a->sync_dlg) {          /* stick edges and Sword/Magic: list, caret, Space, Backspace */
        static const struct { int dir, sym; } dm[] = { { DIR_UP, SDLK_UP }, { DIR_DOWN, SDLK_DOWN }, { DIR_LEFT, SDLK_LEFT }, { DIR_RIGHT, SDLK_RIGHT } };
        int nb = touch_buttons(&a->touch) & ~a->touch_prev_btn;
        uint8_t ed = (uint8_t)(tdirs & ~a->touch_prev_dirs);
        if (a->modern_ui) { nb |= a->touch.latch_btns & 3; ed |= a->touch.latch_stick; }   /* #152: a tap that came and went inside one wait counts too (#143's latch) */
        for (int i = 0; i < 4; i++) if ((ed & dm[i].dir) && a->rest_qn < 16) a->rest_q[a->rest_qn++] = dm[i].sym;
        /* Modern UI (#152): SWORD is OK and MAGIC is BACK; classic: Space and Backspace */
        if ((nb & 1) && a->rest_qn < 16) a->rest_q[a->rest_qn++] = a->modern_ui ? REST_Q_PI | PI_OK : SDLK_SPACE;
        if ((nb & 2) && a->rest_qn < 16) a->rest_q[a->rest_qn++] = a->modern_ui ? REST_Q_PI | PI_BACK : SDLK_BACKSPACE;
        touch_take(&a->touch, NULL);             /* #143: a dialog's taps were keys; the next game step must not see them again */
        uint8_t sd = a->modern_ui ? pad_stick_dirs(a) : 0;   /* #152: the pad's stick moves a dialog's list or digit, one step a push */
        for (int i = 0; i < 4; i++) if ((sd & dm[i].dir) && !(a->pad_dlg_dirs & dm[i].dir) && a->rest_qn < 16) a->rest_q[a->rest_qn++] = dm[i].sym;
        a->pad_dlg_dirs = sd;
    }
    a->touch_prev_dirs = tdirs;
    a->touch_prev_btn = touch_buttons(&a->touch);
    if (a->touch.presses != a->touch_presses_seen) {     /* #139: a control was pressed: a haptic tick */
        a->touch_presses_seen = a->touch.presses;
        if (a->haptics) platform_haptic_tick();
    }
    turbo_poll(a);
}

/* The window title's pause hint, so the state is discoverable without a font:
 * the engines own the framebuffer and this file must not draw into it.  The
 * base title is kept because pause flips *inside* frame_wait, long after the
 * engine set it -- without this the hint never actually appeared. */
static void title_apply(App *a)
{
    char t[960];
#ifdef ZEL_MENU
    snprintf(t, sizeof t, "%s%s", a->paused ? "[PAUSED]  " : "", a->title_base);   /* #139: the menu says the rest */
#else
    snprintf(t, sizeof t, "%s%s", a->paused ? "[PAUSED - Esc/Enter resume, Q quit]  " : "", a->title_base);
#endif
    SDL_SetWindowTitle(a->win, t);
}
static void title_paused(App *a, const char *base)
{
    snprintf(a->title_base, sizeof a->title_base, "%s", base);
    title_apply(a);
}

#ifdef __EMSCRIPTEN__
/* Save sync in the web build (#55).  No threads: a push queued by the save hook
 * runs here, in frame_wait, right after a frame was presented -- never deep in
 * the engine's call stack.  The fetch yields to the browser (net_fetch.c, every
 * request capped at 8 s); a dead server costs one short hitch, not a hang. */
static void (*web_push_fn)(void *);
static void *web_push_arg;
static void web_push_run(void)
{
    if (!web_push_fn) return;
    void (*f)(void *) = web_push_fn; web_push_fn = NULL;
    f(web_push_arg);
}
static void *web_push_spawn(void (*fn)(void *), void *arg) { web_push_fn = fn; web_push_arg = arg; return &web_push_fn; }
static void web_push_join(void *h) { (void)h; web_push_run(); }
#endif

#ifdef __EMSCRIPTEN__
/* The display frames (requestAnimationFrame) as a clock (#131): one persistent callback keeps the time and count of the
 * last frame in Module.zelVs, and wakes whatever smooth_vs_wait is parked on it. */
EM_JS(void, smooth_vs_init, (void), {
    if (Module.zelVs) return;
    var v = Module.zelVs = { n: 0, ts: 0, w: null };
    var f = function (t) {
        v.n++; v.ts = t;
        requestAnimationFrame(f);
        var w = v.w; if (w) { v.w = null; w(); }
    };
    requestAnimationFrame(f);
});
EM_JS(double, smooth_vs_ts, (void), { return Module.zelVs ? Module.zelVs.ts : 0; });
/* Park until the next display frame begins (1) or `ms` pass (2: a hidden tab has no frames).  The wake is inside the
 * frame's own callback, so a picture drawn right after it goes out with that frame. */
EM_ASYNC_JS(int, smooth_vs_wait, (int ms), {
    var v = Module.zelVs;
    return await new Promise(function (resolve) {
        var to = setTimeout(function () { v.w = null; resolve(2); }, ms);
        v.w = function () { clearTimeout(to); resolve(1); };
    });
});
#endif
static double smooth_now_ms(void)
{
#ifdef __EMSCRIPTEN__
    return emscripten_get_now();
#else
    return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
#endif
}


static void cavern_draw(App *a, Game *g, const SmoothOfs *so);
static void town_draw(App *a, Town *t, const SmoothOfs *so);

/* --smooth-log (#131): "SM <kind> <ms since the first> <step> ..." lines.  P = a present (t = the progress it
 * showed, then wx wy hx hy, new-step flag, what woke the wait), S = a step, k = a between-step present
 * that smooth_tick declined (g too soon after the last, s same picture, l past the deadline). */
static double smlog_ms(App *a)
{
    (void)a;
    return smooth_now_ms();
}
static double smlog_vs(void)
{
#ifdef __EMSCRIPTEN__
    return smooth_vs_ts();
#else
    return 0;
#endif
}
/* the clock of one display frame = the time its requestAnimationFrame callback began.  A picture drawn now goes out with the
 * frame whose callback we are in (we woke from it), else with the next one; 0 when there is no frame clock (native, a hidden tab) */
#define SM_EPS_MS 2.0                   /* a step due this soon after a frame began is begun by that frame */
#ifndef __EMSCRIPTEN__
/* #161: does the native display frame clock pace this wait?  Smooth scrolling or the step lock is on, in a window, with a
 * picture to hold, and not in fast-forward (its own pace) */
static int fc_active(const App *a)
{
    return (a->smooth || a->smooth_lock) && a->ren && !a->headless && !a->trace_f && !a->turbo && a->pf_w > 0;
}
static int lock_active(const App *a) { return a->smooth_lock && fc_active(a); }
#endif
/* the display period the slide is spread with: the web's measured frames, the native frame clock's */
static double fc_period(const App *a)
{
#ifdef __EMSCRIPTEN__
    return a->vs.period;
#else
    (void)a; return fclock_period();
#endif
}
static double vs_slot(App *a)
{
#ifdef __EMSCRIPTEN__
    if (!a->smooth || a->turbo) return 0;
    smooth_vs_init();
    double ts = smooth_vs_ts();
    if (a->vs.period <= 0) smooth_vsync_init(&a->vs);
    if (ts <= 0 || emscripten_get_now() - ts > 4 * a->vs.period + 20) return 0;
    if (ts != a->vs.last) smooth_vsync_update(&a->vs, ts);
    return a->sm_woke == 1 ? ts : ts + a->vs.period;
#else
    return fc_active(a) ? a->fc_ts : 0;   /* #161: the frame being drawn (a picture drawn now goes out with it) */
#endif
}
/* an SDL_GetPerformanceCounter() deadline in the frame clock's milliseconds */
static double deadline_ms(Uint64 c)
{
    return smooth_now_ms() + (double)(int64_t)(c - SDL_GetPerformanceCounter()) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}
static void smlog_present(App *a, double t, const SmoothOfs *o, int newstep)
{
    if (!a->smlog || !a->smooth) return;
    fprintf(stderr, "SM P %.3f %u %.4f %d %d %d %d %d %d %.3f\n", smlog_ms(a), a->sm_step_no, t, o->wx, o->wy, o->hx, o->hy, newstep, a->sm_woke, smlog_vs());
    if (a->scene == 1)                  /* #138: where each enemy is drawn (screen px of its cell + its offset), for measuring the glides */
        for (int i = 0; i < MAX_OBJS; i++)
            if (a->sm.obj[i].ok)
                fprintf(stderr, "SM O %u %d %d %d %d %d\n", a->sm_step_no, i, a->sm.obj[i].type & 0xFF,
                        a->sm.obj[i].x * 8 + o->ox[i], a->sm.obj[i].y * 8 + o->oy[i], a->sm.mode);
}
static void smlog_skip(App *a, char why, double t)
{
    if (a->smlog) fprintf(stderr, "SM k %.3f %u %.4f %c %d\n", smlog_ms(a), a->sm_step_no, t, why, a->sm_woke);
}

/* One between-step present of a sliding step (#127): where the step is in its interval
 * picks the offsets; nothing is drawn when they quantise to what is already shown, or
 * sooner than the display period after the last one.  Returns 1 if it drew. */
/* the step's offsets at progress t, in the mode the step was taken in (#138) */
static void smooth_tick_eval(App *a, int town, double t, SmoothOfs *o)
{
    if (town) smooth_eval(a->tsm.mode, &a->tsm.start, &a->tsm.end, t, o);
    else smooth_at(&a->sm, t, o);
}

static int smooth_tick(App *a, Game *g, Uint64 next, double period_ms)
{
    if (!a->smooth || !a->sm_live || a->turbo || a->paused || a->mv_open || a->headless) return 0;
    int town = a->scene == 2;
    double slot = a->sm_ts0 > 0 ? vs_slot(a) : 0;
    if (slot > 0) {
        /* the display frames are the clock (#131): one picture per frame, drawn in that frame's callback, at the progress
         * its frame time gives within the K frames the step will last; the last picture is the one before the next step's */
        if (a->sm_woke != 1) return 0;
        if (slot <= a->sm_drawn_ts) { smlog_skip(a, 'd', 0); return 0; }
        if (!a->sm_frames) {
#ifndef __EMSCRIPTEN__
            if (lock_active(a)) a->sm_frames = smooth_lock_frames(period_ms, fc_period(a));   /* #161: the step's own length */
            else
#endif
            a->sm_frames = smooth_frames_to(deadline_ms(next), a->sm_ts0, fc_period(a), SM_EPS_MS);
            if (a->smlog) fprintf(stderr, "SM K %.3f %u %d %.3f %.4f\n", smlog_ms(a), a->sm_step_no, a->sm_frames, a->sm_ts0, fc_period(a));
        }
#ifdef __EMSCRIPTEN__
        double p = smooth_frame_progress(slot, a->sm_ts0, a->sm_frames, a->vs.period);
#else
        /* #161: native frames are counted (a refresh is a refresh even if its callback came late) */
        double p = smooth_progress((double)(int32_t)(a->fc_no - a->sm_f0), (double)a->sm_frames);
#endif
        SmoothOfs v;
        smooth_tick_eval(a, town, p, &v);
        if (smooth_same(&v, &a->sm_ofs)) { smlog_skip(a, 's', p); return 0; }
        a->sm_ofs = v;
        pres_kind = 'I';
        if (town) town_draw(a, &a->sh.town, &v); else cavern_draw(a, g, &v);
        smlog_present(a, p, &v, 0);
        a->sm_presents++;
        return 1;
    }
    Uint64 freq = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    double left = (double)((int64_t)(next - now)) * 1000.0 / (double)freq;
    double prog = smooth_progress(period_ms - left, period_ms);
    if (now >= next) { smlog_skip(a, 'l', prog); return 0; }
    if ((double)(now - a->sm_last_pc) * 1000.0 / (double)freq < a->sm_gap_ms) { smlog_skip(a, 'g', prog); return 0; }
    SmoothOfs o;
    smooth_tick_eval(a, town, prog, &o);
    if (smooth_same(&o, &a->sm_ofs)) { smlog_skip(a, 's', prog); return 0; }
    a->sm_ofs = o;
    pres_kind = 'I';
    if (town) town_draw(a, &a->sh.town, &o); else cavern_draw(a, g, &o);
    smlog_present(a, prog, &o, 0);
    a->sm_last_pc = now;
    a->sm_presents++;
    return 1;
}

#ifndef __EMSCRIPTEN__
/* #161: arm the lock for a wait that ends `n` refreshes after the step's first (the first lock, or one after a stall or a
 * pause, counts from the frame now), and after it, note the frame the new step begins in */
static void lock_arm(App *a, int n)
{
    int32_t since = (int32_t)(a->fc_no - a->lk_step);
    if (!a->lk_step || since < 0 || since > 4 * n + 4) a->lk_step = a->fc_no;
    a->lk_due = a->lk_step + (uint32_t)n; a->lk_armed = 1;
    if (a->smlog) fprintf(stderr, "SM L %.3f %u from=%u due=%u frames=%d period=%.4f src=%s\n", smooth_now_ms(), a->sm_step_no,
                          a->lk_step, a->lk_due, n, fclock_period(), fclock_source_name());
}
static void lock_done(App *a)
{
    int ok = a->lk_armed;
    a->lk_armed = 0;
    a->lk_step = ok && (int32_t)(a->fc_no - a->lk_due) <= 0 ? a->lk_due : a->fc_no;
}
#endif

/* Wait until `*stop`, pumping events; while paused, keep pumping and hold the frame clock so resuming does not
 * fast-forward.  `*next` is the frame's own deadline: the slide of smooth mode is measured against it, and a
 * pause restarts both.  A whole frame is `stop == next`; the half-frame wait of a swing (present) stops early. */
static void frame_wait_to(App *a, Game *g, Uint64 *next, Uint64 *stop)
{
    Uint64 freq = SDL_GetPerformanceFrequency(), now;
#ifdef __EMSCRIPTEN__
    int slept = 0;
#else
    if (a->win && !a->headless) {            /* #143: the hold presents' pace; asked each frame, a window can change screens */
        SDL_DisplayMode dm;
        int di = SDL_GetWindowDisplayIndex(a->win);
        a->disp_ms = (di >= 0 && SDL_GetCurrentDisplayMode(di, &dm) == 0 && dm.refresh_rate >= 30 && dm.refresh_rate <= 500)
                   ? 1000.0 / dm.refresh_rate : 1000.0 / 60;
        fclock_set_nominal(a->disp_ms);
        if (fclock_forced() || fclock_source() == FCLOCK_CHOREO) a->disp_ms = fclock_period();   /* #161: the clock knows better */
    }
    /* #161: a real wait (not the shop's events-only call) is paced by the display frame clock while it is active */
    const int fc_wait = !a->headless && (int64_t)(*stop - SDL_GetPerformanceCounter()) > 0;
#endif
    for (;;) {
        pump_events(a, g);
#ifdef __ANDROID__
        if (a->bg_flush) { a->bg_flush = 0; break; }   /* let this frame end: the background save runs in frame_done */
#endif
        if (a->mv_open) a->esc_edge = 0;                 /* Esc closed the viewer; it is not a pause */
#ifdef ZEL_MENU
        if (a->esc_edge) { a->esc_edge = 0; menu_toggle(a); }     /* #139: Esc / Back / Start open the in-game menu */
#else
        if (a->esc_edge) { a->esc_edge = 0; a->paused = !a->paused; title_apply(a); }
#endif
        if (a->quit) { mv_close(a); break; }
        if (a->mv_open || a->paused) a->split_pend = 0;  /* their redraws show a->tex, which already holds the whole step */
        if (a->mv_open) {                                /* the map viewer holds the game: redraw it (the marker blinks) */
            a->zoomable = a->pf_zoom;
            present_frame(a, a->pf_w, a->pf_h);
            a->zoomable = 0;
            SDL_Delay(16);
            *next = *stop = SDL_GetPerformanceCounter();
            continue;
        }
        if (a->paused) {
            if (a->wide_dirty && a->scene == 1) cavern_draw(a, g, NULL);       /* W while paused: show the other view */
            if (a->sm_live) { a->sm_live = 0; if (a->scene == 1) cavern_draw(a, g, NULL); else if (a->scene == 2) town_draw(a, &a->sh.town, NULL); }   /* hold the settled picture, not a mid-slide one */
            /* keep redrawing the held picture, so Z / F3 and their OSD message show while paused */
            if (a->pf_w > 0) { a->zoomable = a->pf_zoom; present_frame(a, a->pf_w, a->pf_h); a->zoomable = 0; }
            SDL_Delay(16); *next = *stop = SDL_GetPerformanceCounter(); continue;
        }
        now = SDL_GetPerformanceCounter();
        int due = now >= *stop;
#ifndef __EMSCRIPTEN__
        /* #143 split step: the second picture (the whole step) one display refresh after the first (the scenery).  The
         * deadline is untouched, so the step rate is too; split_wanted only splits when there is room for it. */
        if (a->split_pend && !(fc_wait && fc_active(a))) {
            double since = (double)(now - a->pres_pc) * 1000.0 / (double)freq;
            if (due || a->turbo || since >= a->disp_ms) { a->split_pend = 0; if (a->ren && a->pf_w > 0) { pres_kind = '2'; present_hold(a, 1); } continue; }
        }
#endif
#ifndef __EMSCRIPTEN__
        if (fc_wait && fc_active(a)) {
            /* #161 the display frame clock paces the wait: one picture per refresh (the step's, a slide's, the split's second
             * part or the held one), and the step begins in the first refresh at or past its deadline (or, locked, exactly
             * lock_frames refreshes after the last step began).  No present is held back near the deadline any more: the
             * frames are known, so the step's picture goes out in the refresh after the last held one. */
            if (!a->fc_fresh) {
                uint32_t no; double ts;
                if (fclock_wait(a->fc_no, a->disp_ms + 2.0, &no, &ts)) {
                    if (a->smlog && no - a->fc_no > 1 && a->fc_no) fprintf(stderr, "SM M %.3f %u %u\n", smlog_ms(a), a->fc_no, no - a->fc_no - 1);
                    a->fc_no = no; a->fc_ts = ts; a->fc_fresh = 1; a->fc_miss_pc = 0;
                } else {                                 /* no frame (the screen is off, the clock failed): the timer, after 50 ms */
                    Uint64 pc = SDL_GetPerformanceCounter();
                    if (!a->fc_miss_pc) a->fc_miss_pc = pc;
                    if (pc >= *stop && (double)(pc - a->fc_miss_pc) * 1000.0 / (double)freq > 50.0) { a->lk_armed = 0; break; }
                    continue;
                }
            }
            if (a->lk_armed && a->smooth_lock) due = (int32_t)(a->fc_no - a->lk_due) >= 0;
            else due = smooth_frame_due(deadline_ms(*stop), a->fc_ts, SM_EPS_MS);
            if (due) { a->split_pend = 0; break; }       /* the step's picture goes out in this frame */
            a->sm_woke = 1;
            if (a->split_pend) { a->split_pend = 0; pres_kind = '2'; present_hold(a, 1); continue; }
            if (a->pic_pend) { present_hold(a, 1); continue; }
            if (!((a->scene == 1 || a->scene == 2) && g && smooth_tick(a, g, *next, frame_period_ms(a, a->frame_ms))))
                present_hold(a, 0);
            a->fc_fresh = 0;
            continue;
        }
#endif
        const int sm_scene = (a->scene == 1 || a->scene == 2) && g && a->smooth && !a->turbo;
        if (sm_scene && a->sm_woke == 1) {
            /* woken by a display frame: the step is begun by the first frame at or past its deadline, not by the timer in
             * between, so it goes out with that frame and its length in frames is known (smooth.h) */
            double slot = vs_slot(a);
            if (slot > 0) due = smooth_frame_due(deadline_ms(*stop), slot, SM_EPS_MS);
        }
#ifndef __EMSCRIPTEN__
        if (a->pic_pend && a->ren && a->pf_w > 0 && (double)(now - a->pres_pc) * 1000.0 / (double)freq >= a->disp_ms - 0.5) {
            present_hold(a, 1);                  /* #155: the fast printer's latest glyphs, once a refresh */
            continue;
        }
#endif
        if (due) break;
        Uint64 rem = (*stop - now) * 1000 / freq;
        int sm_drew = (a->scene == 1 || a->scene == 2) && g && smooth_tick(a, g, *next, frame_period_ms(a, a->frame_ms));
#ifdef __EMSCRIPTEN__
        (void)sm_drew;
        slept = 1;
        if (sm_scene) {
            smooth_vs_init();           /* smooth: wake at the display's rate (in its callback), or after the deadline if frames have stopped */
            a->sm_woke = smooth_vs_wait((int)(rem + 2 * (Uint64)a->vs.period + 1));
        } else {
            a->sm_woke = 0;
            emscripten_sleep((unsigned)(rem ? rem : 1));    /* ASYNCIFY: sleep to the frame deadline in the browser instead of spinning */
        }
#else
        /* #143: present every display refresh while the step waits.  The game still moves once a step on this timer
         * (the deadline is untouched), but the touch overlay (the stick knob, a pressed button), the OSD and the map
         * viewer's town note are drawn over the held picture each refresh, instead of 12-15 times a second.
         *  - Paced by the display period since the last present began, not by letting a vsync'd present block on its
         *    own: presenting as fast as the swap allows fills the swap chain, and every step's picture would then wait
         *    one or two refreshes in the queue behind held ones.  At or under the display rate the queue stays empty
         *    and the step's picture goes out on the next refresh, as before.  A GPU with vsync off cannot busy-loop.
         *  - Never within a refresh of the deadline, so a present that does block cannot make the step late.
         *  - Not in fast-forward (its own pictures come faster than this), nor while smooth scrolling slides a step:
         *    smooth_tick presents the in-between pictures then, and two presents in one refresh would fight. */
        if (a->ren && !a->headless && !a->turbo && !a->sm_live && !sm_drew && a->pf_w > 0 && a->disp_ms > 0) {
            Uint64 pc = SDL_GetPerformanceCounter();
            double since = (double)(pc - a->pres_pc) * 1000.0 / (double)freq;
            double left = (double)(int64_t)(*stop - pc) * 1000.0 / (double)freq;
            if (since >= a->disp_ms && left > a->disp_ms + 1.0) { present_hold(a, 0); continue; }
        }
        SDL_Delay(rem > 2 ? 1 : 0);
#endif
    }
#ifdef __EMSCRIPTEN__
    if (!slept) emscripten_sleep(0);   /* ASYNCIFY: still hand the thread back once a frame */
    web_push_run();                    /* a queued save-sync push (#55) */
#endif
}

/* The start of the frame's clock: where the previous frame's deadline left it (or now, after a stall).  Fast-forward
 * keeps no debt: a device that cannot run TURBO_MULT times as fast just runs as fast as it can, and the clock
 * restarts when the hold begins or ends -- a second of fast-forward frames still owed when it ends used to be paid
 * back at normal speed afterwards, so the game ran up to a second behind the keys. */
static Uint64 frame_clock_base(App *a, const Uint64 *next)
{
    Uint64 freq = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    int reset = a->clock_reset;
    a->clock_reset = 0;
    audio_sfx_pace(0);                  /* #155: a frame that is not a shop's: the effects go to the driver as the game makes them */
    return (*next == 0 || reset || now > *next + (a->turbo ? 0 : freq)) ? now : *next;
}

/* Wait out one frame (4*speed ticks), pumping events. */
static void frame_wait_period(App *a, Game *g, Uint64 *next, double ms)
{
    Uint64 freq = SDL_GetPerformanceFrequency();
    *next = frame_clock_base(a, next);
    *next += (Uint64)(ms / 1000.0 * (double)freq);
#ifndef __EMSCRIPTEN__
    if (lock_active(a) && (int64_t)(*next - SDL_GetPerformanceCounter()) > 0) {
        /* #161 "Lock step to display": the step lasts exactly lock_frames refreshes from the one the last step began in.  The
         * timer deadline stays only as the fallback for a clock that stops; afterwards the timer owes nothing. */
        lock_arm(a, smooth_lock_frames(ms, fclock_period()));
        frame_wait_to(a, g, next, next);
        lock_done(a);
        *next = SDL_GetPerformanceCounter();
        return;
    }
#endif
    frame_wait_to(a, g, next, next);
}
static void frame_wait(App *a, Game *g, Uint64 *next) { frame_wait_period(a, g, next, frame_period_ms(a, a->frame_ms)); }

/* The analogue stick counts as a direction past half deflection. */
#define PAD_DEAD 16000
static uint8_t pad_dirs(App *a)
{
    if (!a->pad) return 0;
    SDL_GameController *c = a->pad;
    const Input *in = &a->in;
    uint8_t d = 0;
    if (input_pad_down(in, ACT_UP, c)    || SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY) < -PAD_DEAD) d |= DIR_UP;
    if (input_pad_down(in, ACT_DOWN, c)  || SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY) >  PAD_DEAD) d |= DIR_DOWN;
    if (input_pad_down(in, ACT_LEFT, c)  || SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX) < -PAD_DEAD) d |= DIR_LEFT;
    if (input_pad_down(in, ACT_RIGHT, c) || SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX) >  PAD_DEAD) d |= DIR_RIGHT;
    return d;
}
static uint8_t pad_btns(App *a)
{
    if (!a->pad) return 0;
    uint8_t b = 0;
    if (input_pad_down(&a->in, ACT_SWORD, a->pad)) b |= 1;   /* sword */
    if (input_pad_down(&a->in, ACT_MAGIC, a->pad)) b |= 2;   /* magic */
    return b;
}
static int pad_menu(App *a)
{
    return input_pad_down(&a->in, ACT_MENU, a->pad) || touch_menu_held(&a->touch);
}

/* Keyboard movement from the binding table; `town` picks the town defaults. */
static uint8_t key_dirs(const App *a, const Uint8 *k, int town)
{
    uint8_t d = 0;
    if (input_key_down(&a->in, ACT_UP, town, k, 0))    d |= DIR_UP;
    if (input_key_down(&a->in, ACT_DOWN, town, k, 0))  d |= DIR_DOWN;
    if (input_key_down(&a->in, ACT_LEFT, town, k, 0))  d |= DIR_LEFT;
    if (input_key_down(&a->in, ACT_RIGHT, town, k, 0)) d |= DIR_RIGHT;
    return d;
}
static uint8_t key_btns(const App *a, const Uint8 *k, int town, int combo)
{
    uint8_t b = 0;
    if (input_key_down(&a->in, ACT_SWORD, town, k, combo)) b |= 1;
    if (input_key_down(&a->in, ACT_MAGIC, town, k, combo)) b |= 2;
    return b;
}
static int key_menu(const App *a, const Uint8 *k, int town)
{
    return input_key_down(&a->in, ACT_MENU, town, k, 0);
}

/* F1 / F2, STICK.BIN's own music and sound-effect hotkeys */
static void audio_hotkeys(App *a, const Uint8 *k)
{
    int f1 = input_key_down(&a->in, ACT_MUSIC, 0, k, 0), f2 = input_key_down(&a->in, ACT_SFX, 0, k, 0);
    if (f1 && !f1_was) music_set(a, !music_on);
    if (f2 && !f2_was) sfx_set(a, !sfx_on);
    f1_was = f1; f2_was = f2;
}
#endif

/* the engines carry the Shell in ->user; the front end hangs off shell->user */
static App *app_of(const void *shell_user) { return ((const Shell *)shell_user)->user; }

/* Run the 320x200 pair buffer through the selected video driver.  Every mode
 * but MCGA has a screen of its own size (640x200 on EGA/cga2, 720x348 on
 * Hercules), so the caller has to take the geometry from here too. */
static const uint8_t *video_out(App *a, int *w, int *h)
{
    static uint8_t rgb[VIDEO_MAX_W * VIDEO_MAX_H * 3];
    video_size(a->video, w, h);
    video_to_rgb(a->video, a->fb, rgb);
    return rgb;
}

#ifdef HAVE_SDL
/* Upload a picture of any size to the one streaming texture, re-creating it when the size changes
 * (only on entering or leaving a wide cavern frame). */
static void tex_upload(App *a, const uint8_t *rgb, int w, int h)
{
    if (!a->tex || a->tex_w != w || a->tex_h != h) {
        if (a->tex) SDL_DestroyTexture(a->tex);
        a->tex = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, w, h);
        a->tex_w = w; a->tex_h = h;
        if (!a->tex) { fprintf(stderr, "[video] texture %dx%d: %s\n", w, h, SDL_GetError()); return; }
    }
    SDL_UpdateTexture(a->tex, NULL, rgb, w * 3);
}
#endif

static void usage(void)
{
    fprintf(stderr,
        "usage: zeliard [--dir GAMEDIR] [--map N] [--pos COL ROW] [--town N] [--headless]\n"
        "               [--screenshot N out.png] [--script SCRIPT] [--scale N] [--aspect A] [--filter F] [--fullscreen] [--speed N]\n"
        "               [--frames N] [--sound] [--verbose]\n"
        "               [--no-music] [--speaker | --tandy | --audio adlib|speaker|tandy] [--music N] [--dump-audio FILE.wav]\n"
        "  --dir       directory holding ZELRES1-3.SAR (default: the folder the config\n"
        "              remembered, else zeliard/, ../zeliard/, ./)\n"
        "  --map N     system map index (0 = MP10 .. 0x1E = MPA0; default 0)\n"
        "  --pos C R   hero top-left map cell (default: the MURALLA door in MP10, 61 7)\n"
        "  --town N    start in town N (0 cmap .. 9 esmp; 1 = Muralla) instead of a cavern\n"
        "  --cave I,COL,ROW,SIDE,MAP   harness start option: town cave record I now leads to system map\n"
        "              MAP at COL,ROW (oracle: ORACLE_CAVE, docs/HARNESS.md section 6)\n"
        "  --town-col C / --town-scr S / --town-anim F FACE / --town-npc I F\n"
        "              exact town placement, used by `make verify`\n"
        "  --screenshot N FILE   dump the framebuffer after N rendered frames (implies --headless)\n"
        "  --script S  headless input: tokens like R10 (hold Right 10 frames), UR2, D3, .5 (idle 5),\n"
        "              letters U D L R, X (sword), M (magic), E (Enter = status screen) and\n"
        "              K (the LEVEL/EXP chord), 'C types one key (A-Z, 0-9, '< Backspace),\n"
        "              separated by spaces/commas\n"
        "  --speed N   FF33 speed (frame = 4*N ticks; F9 digit = 10 - N).  A window starts at speed= in the config,\n"
        "              else 4 (digit 6, 67.6 ms); headless runs (--trace, --script, --screenshot) at the loader's 5 (84.5 ms)\n"
        "  --scale N   window scale (default 3)\n"
        "  --aspect A  4:3 (default: the shape the driver's monitor had) or 1:1\n"
        "  --filter F  display filter: integer, sharp (sharp-bilinear, default), smooth, scanlines,\n"
        "              soft-scanlines, crt or crt-curved\n"
        "              (scanlines + aperture grille);\n"
        "              F3 or V cycles them (presentation only, the framebuffer is untouched)\n"
        "  --touch M   on-screen touch controls: auto (default: shown on the first touch,\n"
        "              hidden again by keyboard or controller use), on or off; size, opacity and\n"
        "              height are touch.size / touch.opacity / touch.height in zeliard.ini,\n"
        "              the pill row's place touch.pills=top|bottom\n"
        "  --fullscreen  start full-screen (F or F11, or Alt+Enter, toggles; Esc opens the menu, Q quits)\n"
        "  --menu-layout L  the in-game menu's look: desktop (default) or mobile (the phone layout,\n"
        "              the default on Android); the web page has no in-game menu\n"
        "  --zoom[=N]    start with the decorative border cropped (Z toggles); =N picks a level: 0 off, 1 cropped, 2 and 3 the\n"
        "                --wide view's zoom-out levels (more rows; more rows and columns), which Z then cycles\n"
        "  --wide        the wide cavern view, MCGA only: a 16:10 picture (36 columns instead of 28) and Z's zoom-out levels, up to\n"
        "                62 x 28 cells, all live: the caverns run a 70-column ring (gameplay changes: off by default; W toggles, the\n"
        "                ring follows at once); boss rooms, towns and menus keep the original (never with --trace)\n"
        "  --smooth      slide the cavern or town scroll, parallax layers, hero, NPCs, enemies and shots between game steps (= --smooth=1)\n"
        "  --smooth=N    smooth scrolling mode: 0 off, 1 camera (each move slides over its own step), 2 full (enemies, shots and NPCs\n"
        "                also glide at their own pace), 3 soft (everything eases onto its cell early in the step), 4 hybrid (the\n"
        "                camera slides linearly, enemies, shots and NPCs ease their own moves); T cycles them\n"
        "  --smooth-lock, --no-smooth-lock  lock step to display: each step lasts a whole number of display refreshes\n"
        "                (speed 6 on 120 Hz: 8, so the game runs 1.4%% fast), paced by the display's frame clock\n"
        "                (presentation pacing only; smooth_lock= in the config, off by default; ZEL_DISPLAY_HZ=N, test only,\n"
        "                simulates an N Hz display)\n"
        "  --split-step[=0|1|2|sprites|wipe]  show each cavern / town step in two pictures a display refresh apart:\n"
        "                1 sprites: the scenery first and the sprites with the second; 2 wipe: a band at the bottom of the\n"
        "                playfield first (its height varies per step), as the DOSBox builds tear (presentation only;\n"
        "                split_step= in the config; sprites by default in the native builds: --no-split-step or\n"
        "                --split-step=0 turns it off)\n"
        "  --modern-ui[=0|1], --no-modern-ui  Modern UI: nothing in play needs a keyboard; the touch strip is the\n"
        "                speed's - / + (digits and Y / N only while the game asks for them) and the SPD pill is ZOOM\n"
        "                (on by default on Android, off elsewhere; modern_ui= in the config)\n"
        "  --modern-controls[=0|1], --no-modern-controls  Modern controls: JUMP is its own button (pad A, key D, the touch\n"
        "                JUMP) and Up only enters doors, climbs and rides lifts; pad X attack, Y swipe (the combo), B magic,\n"
        "                Start the status screen, Back the menu (on by default on Android, off elsewhere; modern_controls=)\n"
        "  --fix-feather the Kioku Feather returns the hero to the furthest sage he has spoken to, not always to Muralla\n"
        "                as the original does (gameplay change, off by default; fix_feather= in the config, the menu's Fixes page)\n"
        "  --fast-talk   shops and sages type their text 3x as fast, a blip for every letter (the keys still turn\n"
        "                the pages), and their animations, timed pauses and the dissolves run 4x faster; prices, stock and every outcome\n"
        "                are the original's (real-time pacing only; fast_talk= in the config, the menu's Fixes page)\n"
        "  --video M   render through one of the five original drivers:\n"
        "              mcga (default) cga cga2 ega hgc tandy — the RESOURCE.CFG\n"
        "              `videoDrv` set, at each driver's own screen size\n"
        "  --frames N  quit after N rendered frames (SDL and headless)\n"
        "  --sound     log every FF75 sound request the engine produces\n"
        "  --sword N --shield N --level N --exp N --life N --gold N --bank N --keys N\n"
        "              set the player record directly (the shops do it properly)\n"
        "  --worn N    wear key item N ([9E], also put in the [A1..A5] bag): 1 Feruza shoes\n"
        "              (jump 4), 2 Pirika, 3 Silkarn, 4 Ruzeria shoes, 5 Asbestos cape\n"
        "  --potions L comma list of drug ids 0..7 into the five [A6..AA] slots (Enter -> USE:)\n"
        "  --magic S[=N]  select spell S (1..7) with N charges (max too), marked learned\n"
        "  --spells L  comma list of spell numbers 1..7 to mark learned at [BB..C1]\n"
        "  --sages HH  the sage bits [E5], hex: 80 Marid (Muralla) .. 01 Indihar (Pureza)\n"
        "  --name NAME the NAME.USR the sage's \"Record Experience\" writes\n"
        "  --load NAME restore NAME.USR (town.bin 7592) before starting; the page's\n"
        "              [C4] picks the town and [80]/[83] the column\n"
        "  --save NAME write NAME.usr for the state just set up and exit (kenjpro A862)\n"
        "  --sync status|pull|push [--force]   save sync of the town saves (.usr) with a\n"
        "              zeliard-wasm server (docs/SYNC.md); runs once and exits.  --sync-key KEY\n"
        "              picks/remembers the key, --sync-base URL the server (else zeliard.ini)\n"
        "  --sync status|pull|push [--force]   sync the town saves (.usr) with a zeliard-wasm\n"
        "              server (docs/SYNC.md); runs once and exits.  --sync-key KEY picks and\n"
        "              remembers the key, --sync-base URL the server (else sync_base in zeliard.ini)\n"
        "  --intro / --no-intro   run (or skip) the opening demo; the default is to run it\n"
        "              only on a plain interactive launch, as GAME.BIN does when it was\n"
        "              given no command-line argument\n"
        "  --intro-act N          run only act N of opdemo (1 prologue+title, 2 credits,\n"
        "              3 the storm demo) and exit\n"
        "  --ending    run enddemo (the ending and the credits roll) and exit\n"
        "  --cutscene-frames N    stop a cutscene after N rendered frames\n"
        "  --gd-art NAME OUT.png  render one intro/ending resource (ame.grp, ttl3.grp, ...)\n"
        "              exactly as tools/grp2png.py's render_gd does\n"
        "  --trace DIR the differential harness (docs/HARNESS.md): headless; one line per\n"
        "              frame boundary (fight 717F / town 68ED) to DIR/frames.jsonl, the\n"
        "              harness RNG, and --script advanced one token-frame per boundary.\n"
        "              --frames N stops after N traced frames\n"
        "  --png-every K          with --trace: DIR/frame_NNNNN.png every K traced frames\n"
        "  --state-save-at N FILE with --trace: write a realtime engine state (#52) at trace\n"
        "              frame boundary N (a fight/town frame, not a menu poll) to FILE\n"
        "  --state-load FILE      start from a state written by --state-save-at; the trace\n"
        "              numbering continues at N+1 and the script resumes from that token\n"
        "  --state-dir DIR        where the quick/slot states live (default: SDL_GetPrefPath\n"
        "              \"awkto\"/\"zeliard\"/states, else <gamedir>/states)\n"
        "  --state-inject SPEC    with --trace: queue save:N[:slot] or load:N[:slot] at trace\n"
        "              boundary N (the key path without a keyboard); repeatable\n"
        "  --flag N[=V] set story-flag byte [N] (hex 0..48, docs/STATE_PAGE.md) to V (hex,\n"
        "              default FF) before the save is made / the game starts; repeatable\n"
        "  --pilot ROUTE          with --trace: the autopilot plays ROUTE instead of a\n"
        "              --script, deciding the input at every boundary.  ROUTE is ';'-separated:\n"
        "              town-cave C | town-shop C [MENU] | town-edge 0|1 | door C,R | door -1\n"
        "              (the exit door 72F1 puts down) | cell C,R | break C,R | boss\n"
        "              | keys TOKENS (fed as --script tokens, for a move it cannot find)\n"
        "  --pilot-tail N         idle frames after the route is done (default 10)\n"
        "  --emit-script FILE     with --pilot: write the input it fed as a --script\n"
        "  --trace-fields         list every field name --trace can emit and exit\n"
        "\n"
        "Settings are remembered between runs in zeliard.ini (SDL_GetPrefPath, or\n"
        "$XDG_CONFIG_HOME / $HOME/.config without SDL); command-line flags override it.\n"
        "Headless runs take only the game folder from it.\n");
}

static int script_next(App *a)
{
    while (a->script_left == 0) {
        const char *s = a->script;
        if (!s) return 0;
        while (s[a->script_pos] == ' ' || s[a->script_pos] == ',') a->script_pos++;
        if (!s[a->script_pos]) return 0;
        uint8_t d = 0, b = 0;
        a->script_char = 0; a->script_char_new = 0;
        if (s[a->script_pos] == 'S' || s[a->script_pos] == 's') {
            /* S presses F9 (#116): the kernel's [114] opens "Speed change /
             * Select 0-9:" at the next frame; the tokens that follow are the
             * dialog's keys (see speed_modal).  Port-only, like F. */
            a->speed_req = 1;
            a->script_pos++;
        } else
        if (s[a->script_pos] == 'F' || s[a->script_pos] == 'f') {
            /* F presses F7 (docs/HARNESS.md §2): the kernel's [11E] opens
             * "Restore Game / Sure?(Y/N)" at the next frame; nothing is held.
             * The dialog then reads the tokens that follow (see restore_modal) */
            a->restore_req = 1;
            a->script_pos++;
        } else
        if (s[a->script_pos] == '\'') {
            /* 'C types one key (docs/HARNESS.md §2): FF29 = its ASCII on the
             * token's first frame, nothing held.  A-Z (either case), 0-9, and
             * '< for Backspace (08) -- what STICK's INT 9 table can produce
             * for the sage's name entry (kenjpro A627) */
            char c = s[a->script_pos + 1];
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) a->script_char = (uint8_t)c;
            else if (c == '<') a->script_char = 0x08;
            a->script_char_new = a->script_char != 0;
            a->script_pos += c ? 2 : 1;
        } else
        for (;;) {
            char c = s[a->script_pos];
            if (c == 'U' || c == 'u') d |= DIR_UP;
            else if (c == 'D' || c == 'd') d |= DIR_DOWN;
            else if (c == 'L' || c == 'l') d |= DIR_LEFT;
            else if (c == 'R' || c == 'r') d |= DIR_RIGHT;
            else if (c == 'X' || c == 'x') b |= 1;
            else if (c == 'M' || c == 'm') b |= 2;
            else if (c == 'E' || c == 'e') b |= 4;              /* Enter: the status screen */
            else if (c == 'K' || c == 'k') b |= 8;              /* the FF18 == 0x0286 chord */
            else if (c == '.') ;
            else break;
            a->script_pos++;
        }
        int n = 0;
        while (s[a->script_pos] >= '0' && s[a->script_pos] <= '9') n = n * 10 + (s[a->script_pos++] - '0');
        a->script_dirs = d; a->script_btns = b; a->script_left = n ? n : 1;
    }
    a->script_left--;
    return 1;
}

/* the whole 320x200 screen of a cavern / town frame into a->fb */
static void fb_fight(App *a, Game *g)
{
    if (g->status) memcpy(a->fb, status_framebuffer(g->status), FB_W * FB_H);
    else if (g->tear) memcpy(a->fb, tear_framebuffer(g->tear), FB_W * FB_H);
    else render_frame(a->fb, g, &a->sh.hero);
    render_hud(a->fb, g, &a->sh.font, &a->sh.tfont, map_place_record(g->map));
    itemp_hud(a->fb, &a->sh.pics, &a->sh.tfont, g);
    if (!g->tear) tear_draw_slots(a->fb, g, &a->sh.tear_art);   /* GAME.BIN A18E -> A3A5 */
}
static void fb_town(App *a, Town *t)
{
    if (t->status) memcpy(a->fb, status_framebuffer(t->status), FB_W * FB_H);
    else if (t->shop) memcpy(a->fb, shop_framebuffer(t->shop), FB_W * FB_H);
    else town_render(a->fb, t);
    render_hud(a->fb, t->g, &a->sh.font, &a->sh.tfont, town_place_record(t->map));
    if (t->shop && !t->status) shop_hud_place(a->fb, &a->sh.tfont, t->shop);   /* #78 */
    itemp_hud(a->fb, &a->sh.pics, &a->sh.tfont, t->g);
    tear_draw_slots(a->fb, t->g, &a->sh.tear_art);
}
static int fb_write_png(App *a, const char *path)
{
    int vw, vh;
    const uint8_t *rgb = video_out(a, &vw, &vh);
    if (png_write_rgb(path, rgb, vw, vh)) { fprintf(stderr, "cannot write %s\n", path); return -1; }
    return 0;
}

static void dump_png(App *a, Game *g)
{
    fb_fight(a, g);
    if (fb_write_png(a, a->shot_path) == 0) fprintf(stderr, "wrote %s (frame %u, hero map (%d,%d) scr (%d,%d) scroll (%d,%d))\n", a->shot_path,
                 g->frame_no, game_hero_map_col(g), game_hero_map_row(g), g->hero_scr_col, g->hero_scr_row,
                 g->scroll_col, g->scroll_row);
}

/* ------------------------------------------- F7 "Restore Game" (#42) */
/* The original polls the kernel's [11E] in the town frame (68DC) and the
 * cavern frame (716E); on F7 the screen freezes under restore.c's two dialogs.
 * Here the same: a modal loop over the frame the engine just drew, fed by the
 * keyboard (SDL) or by --script tokens (headless: Y / N as 'Y 'N, letters and
 * '< as for the sage's name entry, U D L R move, X = Space, E = Enter, M = Esc).
 * Presentation and input only; the load itself runs at the frame's end
 * (state_frame_done -> restore_commit), the --load path.  Not honoured under
 * --trace (the harness input has no F7), nor while a shop, the status screen
 * or a dialogue box owns the frame: those wait loops do not return here. */
#ifdef HAVE_SDL
static int restore_sdl_key(int sym, char *ch)
{
    *ch = 0;
    switch (sym) {
    case SDLK_UP: return RK_UP;       case SDLK_DOWN: return RK_DOWN;
    case SDLK_LEFT: return RK_LEFT;   case SDLK_RIGHT: return RK_RIGHT;
    case SDLK_SPACE: return RK_TAKE;
    case SDLK_RETURN: case SDLK_KP_ENTER: return RK_ACCEPT;
    case SDLK_BACKSPACE: return RK_BACKSPACE;
    case SDLK_ESCAPE: return RK_CANCEL;
    default: break;
    }
    if (sym >= SDLK_a && sym <= SDLK_z) { *ch = (char)('A' + (sym - SDLK_a)); return RK_CHAR; }
    if (sym >= SDLK_0 && sym <= SDLK_9) { *ch = (char)('0' + (sym - SDLK_0)); return RK_CHAR; }
    return RK_NONE;
}
#endif

static void restore_modal(App *a, Game *g, Town *t)
{
    Restore *r = &a->rest;
    a->restore_req = 0;
    if (a->trace_f || a->quit) return;
    if (t ? (t->shop || t->status || t->dlg.active) : (g->status || g->tear)) return;
    restore_open(r);
    a->rest_qn = 0;
#ifdef HAVE_SDL
    static Uint64 next = 0;
    next = 0;
#endif
    while (r->state && !a->quit) {
        if (t) fb_town(a, t); else fb_fight(a, g);
        restore_draw(r, &a->sh, a->fb);
        int key = RK_NONE; char ch = 0;
        if (a->headless) {
            if (a->shot_path) fb_write_png(a, a->shot_path);    /* the dialog's last picture stays */
            if (!script_next(a)) { r->state = RS_CLOSED; audio_music_pause(0); break; }
            if (a->script_char_new) {
                ch = (char)a->script_char; a->script_char_new = 0;
                key = ch == 0x08 ? RK_BACKSPACE : RK_CHAR;
            }
            else if (a->script_btns & 4)                    key = RK_ACCEPT;
            else if (a->script_btns & 1)                    key = RK_TAKE;
            else if (a->script_dirs & DIR_UP)               key = RK_UP;
            else if (a->script_dirs & DIR_DOWN)             key = RK_DOWN;
            else if (a->script_dirs & DIR_LEFT)             key = RK_LEFT;
            else if (a->script_dirs & DIR_RIGHT)            key = RK_RIGHT;
            else if (a->script_btns & 2)                    key = RK_CANCEL;
            a->restore_req = 0;                             /* an F inside the dialog is nothing */
        }
#ifdef HAVE_SDL
        else {
            int vw, vh;
            const uint8_t *rgb = video_out(a, &vw, &vh);
            tex_upload(a, rgb, vw, vh);
            a->zoomable = 1;                                /* the F7 / F9 dialogs sit over the game screen */
            present_frame(a, vw, vh);
            a->zoomable = 0;
            frame_wait(a, g, &next);                        /* pumps events into rest_q */
            if (a->rest_qn) {
                int sym = a->rest_q[0], pin = a->modern_ui ? prompt_pin(sym) : PI_NONE;
                memmove(a->rest_q, a->rest_q + 1, (size_t)(--a->rest_qn) * sizeof a->rest_q[0]);
                if (sym & REST_Q_TAP) restore_tap(r, &a->sh, sym & 1023, (sym >> 10) & 1023);
                else if (pin) {                             /* #152 Modern UI: the stick, OK and BACK (prompt.c) */
                    int ks[2], n = prompt_restore_keys(r->state, pin, ks), was = r->state;
                    for (int i = 0; i < n; i++) restore_key(r, &a->sh, ks[i], 0);
                    if (was == RS_CONFIRM && r->state == RS_PICK) prompt_restore_highlight(r);
                }
                else key = restore_sdl_key(sym, &ch);
            }
        }
#endif
        int was = r->state;
        if (key != RK_NONE) restore_key(r, &a->sh, key, ch);
#ifdef HAVE_SDL
        if (a->modern_ui && !a->headless && was == RS_CONFIRM && r->state == RS_PICK) prompt_restore_highlight(r);   /* #152: Y typed */
#endif
    }
    if (a->quit && r->state) { r->state = RS_CLOSED; audio_music_pause(0); }
    a->restore_req = 0;
}

/* ------------------------------------------- F9 "Speed change" (#116) */
/* Kernel [114] (STICK 07B6), polled next to [11E] in the same frame chain
 * (fight.bin 715F, town.bin 68C8).  Same modal shape as restore_modal: the
 * frozen frame under speed.c's box, keys from SDL or --script tokens (headless:
 * 'C a digit, any other token is "any key", M closes).  A digit sets FF33,
 * which paces every later frame (a->frame_ms), including the dialog's own. */
#ifdef HAVE_SDL
static int speed_sdl_key(int sym, int *digit)
{
    *digit = -1;
    if (sym >= SDLK_0 && sym <= SDLK_9) { *digit = sym - SDLK_0; return SPK_DIGIT; }
    if (sym >= SDLK_KP_1 && sym <= SDLK_KP_9) { *digit = sym - SDLK_KP_1 + 1; return SPK_DIGIT; }
    if (sym == SDLK_KP_0) { *digit = 0; return SPK_DIGIT; }
    if (sym == SDLK_ESCAPE) return SPK_CANCEL;
    return sym ? SPK_ANY : SPK_NONE;
}
#endif

static void speed_apply(App *a, int ff33)
{
    a->speed = ff33;
    a->frame_ms = SPEED_FRAME_MS(ff33);
    fprintf(stderr, "[speed] FF33 = %d (%.1f ms per frame)\n", ff33, a->frame_ms);
}

#ifdef HAVE_SDL
/* #145: the touch strip's - / + (one F9 digit slower / faster, 0..9), live, with the digit on screen */
static void speed_step(App *a, int dir)
{
    int d = SPEED_DIGIT(a->speed) + dir;
    if (d < 0 || d > 9) return;
    speed_apply(a, 10 - d);
    statekeys_osd(&a->sk, "SPEED %d", d);
}
#endif

static void speed_modal(App *a, Game *g, Town *t)
{
    SpeedDlg *d = &a->spd;
    a->speed_req = 0;
    if (a->trace_f || a->quit) return;
    if (t ? (t->shop || t->status || t->dlg.active) : (g->status || g->tear)) return;
    speed_open(d, a->speed);
    a->rest_qn = 0;
#ifdef HAVE_SDL
    static Uint64 next = 0;
    next = 0;
#endif
    while (d->state && !a->quit) {
        if (t) fb_town(a, t); else fb_fight(a, g);
#ifdef HAVE_SDL
        d->modern = a->modern_ui && !a->headless;          /* #152: the digit on offer, moved by Up / Down */
#endif
        speed_draw(d, &a->sh, a->fb);
        int key = SPK_NONE, digit = -1;
        if (a->headless) {
            if (a->shot_path) fb_write_png(a, a->shot_path);    /* the dialog's last picture stays */
            if (!script_next(a)) { d->state = SP_CLOSED; break; }
            if (a->script_char_new) {
                a->script_char_new = 0;
                if (a->script_char >= '0' && a->script_char <= '9') { key = SPK_DIGIT; digit = a->script_char - '0'; }
                else key = SPK_ANY;
            }
            else if (a->script_btns & 2) key = d->state == SP_DIGIT ? SPK_CANCEL : SPK_ANY;
            else if (a->script_dirs || a->script_btns) key = SPK_ANY;
            a->speed_req = 0; a->restore_req = 0;
        }
#ifdef HAVE_SDL
        else {
            int vw, vh;
            const uint8_t *rgb = video_out(a, &vw, &vh);
            tex_upload(a, rgb, vw, vh);
            a->zoomable = 1;                                /* the F7 / F9 dialogs sit over the game screen */
            present_frame(a, vw, vh);
            a->zoomable = 0;
            frame_wait(a, g, &next);
            if (a->rest_qn) {
                int sym = a->rest_q[0];
                memmove(a->rest_q, a->rest_q + 1, (size_t)(--a->rest_qn) * sizeof a->rest_q[0]);
                int pin = d->modern ? prompt_pin(sym) : PI_NONE;
                if (sym & REST_Q_TAP) key = SPK_ANY;        /* a tap is a fire press */
                else if (pin) key = prompt_speed_key(d, pin, &digit);   /* #152 Modern UI */
                else key = speed_sdl_key(sym, &digit);
            }
        }
#endif
        int v = speed_key(d, key, digit);
        if (v) speed_apply(a, v);
    }
    if (a->quit) d->state = SP_CLOSED;
    a->speed_req = 0;
}

/* ------------------------------------------------- save sync lifecycle (#55 step 2) */
/* synclife.c owns the decisions; this is the thread, the hook and the dialog.
 * Interactive SDL runs only: a headless / scripted / traced run never builds one. */
static SyncLife g_sl;
static void on_usr_saved(const char *dir, const char *name)
{
    (void)dir; (void)name;
    synclife_request_push(&g_sl);                       /* returns at once: the push is on its own thread */
}
#ifdef HAVE_SDL
#ifdef __EMSCRIPTEN__
static const SyncRunner sync_runner = { web_push_spawn, web_push_join };
#else
static int sync_thread_main(void *p)
{
    void **v = p; ((void (*)(void *))v[0])(v[1]); return 0;
}
static void *sync_spawn(void (*fn)(void *), void *arg)
{
    void **v = malloc(2 * sizeof *v);
    if (!v) return NULL;
    v[0] = (void *)fn; v[1] = arg;
    SDL_Thread *t = SDL_CreateThread(sync_thread_main, "zeliard-sync", v);
    if (!t) { free(v); return NULL; }
    /* v is leaked into the thread: freed by sync_join once the thread is done */
    void **h = malloc(2 * sizeof *h);
    if (!h) { SDL_WaitThread(t, NULL); free(v); return NULL; }
    h[0] = t; h[1] = v;
    return h;
}
static void sync_join(void *handle)
{
    void **h = handle;
    SDL_WaitThread(h[0], NULL);
    free(h[1]); free(h);
}
static const SyncRunner sync_runner = { sync_spawn, sync_join };
#endif

/* the "Two saves found for this key" modal, over a black frame, before the
 * first town loads.  Keys come through the same SDL pump as the F7 dialog. */
static int sync_ask_modal(App *a)
{
    SyncDlg d;
    syncdlg_open(&d, synclife_key(&g_sl));
    a->sync_dlg = 1; a->rest_qn = 0;
    Uint64 next = 0;
    while (!d.choice && !a->quit) {
        memset(a->fb, 0, sizeof a->fb);
        syncdlg_draw(&d, &a->sh, a->fb);
        int vw, vh;
        const uint8_t *rgb = video_out(a, &vw, &vh);
        tex_upload(a, rgb, vw, vh);
        present_frame(a, vw, vh);
        frame_wait(a, &a->sh.g, &next);
        while (a->rest_qn) {
            int sym = a->rest_q[0], key = RK_NONE; char ch;
            memmove(a->rest_q, a->rest_q + 1, (size_t)(--a->rest_qn) * sizeof a->rest_q[0]);
            key = restore_sdl_key(sym, &ch);
            if (sym & REST_Q_PI) {                      /* #152 Modern UI: the pad's / touch's OK and BACK */
                static const int pk[] = { RK_NONE, RK_UP, RK_DOWN, RK_LEFT, RK_RIGHT, RK_ACCEPT, RK_CANCEL };
                int p = sym & 0xFF;
                key = p >= 0 && p <= PI_BACK ? pk[p] : RK_NONE;
            }
            syncdlg_key(&d, key);
        }
    }
    a->sync_dlg = 0;
    return d.choice ? d.choice : SLC_CANCEL;            /* closing the window = cancel */
}
#endif

/* INT 61h AH: bit0 sword, bit1 magic.  The kernel latches the press edge in
 * FF1D (btn1_edge) and fight.bin clears it when it consumes it (6EF7). */
static void set_buttons(Game *g, uint8_t b)
{
    if ((b & 1) && !(g->buttons & 1)) g->btn1_edge = 0xFF;
    if ((b & 2) && !(g->buttons & 2)) g->btn2_edge = 0xFF;
    g->buttons = b;
}

/* ------------------------------------------------------------ the harness */
/* docs/HARNESS.md §2/§3.  At boundary n the line for frame n is written (its
 * `input` is what frame n read, i.e. what boundary n-1 applied), then the
 * script's next token-frame is applied for frame n+1 -- to the cavern AND the
 * town input state, because the original keeps one copy (FF16/FF17/FF1D/FF1E)
 * and the next boundary may be in the other engine.  Trace frame 0 resets the
 * harness RNG to 0 and the call counter. */
static void trace_set_input(App *a, uint8_t dirs, uint8_t btns, uint8_t menu)
{
    Game *g = &a->sh.g; Town *t = &a->sh.town;
    g->dirs = dirs; set_buttons(g, btns); g->menu_key = menu;
    if ((btns & 1) && !(t->buttons & 1)) t->btn1_edge = 0xFF;
    if ((btns & 2) && !(t->buttons & 2)) t->btn2_edge = 0xFF;
    t->dirs = dirs; t->buttons = btns; t->menu_key = menu;
}

/* --emit-script: one token-frame more, run-length coded ("R13 .3 X1") */
static void emit_flush(App *a)
{
    if (a->emit_f && a->emit_count) {
        fprintf(a->emit_f, "%s%s%u", a->emit_n++ ? " " : "", a->emit_tok, a->emit_count);
        a->emit_count = 0;
    }
}
static void emit_token(App *a, uint8_t dirs, uint8_t btns)
{
    char tok[12];
    trace_input_token(tok, dirs, btns, 0);
    if (a->emit_count && strcmp(tok, a->emit_tok)) emit_flush(a);
    snprintf(a->emit_tok, sizeof a->emit_tok, "%s", tok);
    a->emit_count++;
}

/* --pilot: the next token-frame from the autopilot (then --pilot-tail idle
 * frames), into the same fields script_next fills */
static int pilot_next(App *a)
{
    a->script_char = 0; a->script_char_new = 0;
    a->script_dirs = 0; a->script_btns = 0;
    if (a->pilot_state == 0) {
        uint8_t d, b;
        int rc = play_pilot(a->pilot, &d, &b);
        if (rc < 0) { a->pilot_state = -1; fprintf(stderr, "[pilot] FAILED: %s\n", a->pilot->msg); return 0; }
        if (rc > 0) { a->pilot_state = 1; fprintf(stderr, "[pilot] route done after %u frames\n", a->trace_n); }
        else { a->script_dirs = d; a->script_btns = b; }
    }
    if (a->pilot_state == 1) {
        if (a->pilot_tail == 0) return 0;
        a->pilot_tail--;
    }
    emit_token(a, a->script_dirs, a->script_btns);
    return 1;
}

/* Take the next token-frame from --script / --pilot and install it as the
 * input for the frame after this boundary.  Also used by --state-load, which
 * resumes mid-script and must apply the boundary's own token before its first
 * frame runs. */
static void harness_advance(App *a)
{
    int more = a->pilot ? pilot_next(a) : script_next(a);
    if (!more && a->max_frames) { a->script_dirs = a->script_btns = 0; more = 1; }   /* --frames: idle on */
    if ((a->max_frames && a->trace_n >= a->max_frames) || !more) {
        a->trace_done = 1; a->quit = 1;
        Town *tw = &a->sh.town;
        tw->quit = 1;                               /* out of any blocking box, shop or menu */
        if (tw->status) tw->status->done = 1;
        if (tw->shop) tw->shop->leave = 1;
        if (a->sh.g.status) a->sh.g.status->done = 1;
        trace_set_input(a, 0, 0, 0);
        return;
    }
    trace_set_input(a, a->script_dirs, (uint8_t)((a->script_btns & 3) | (a->script_btns & 8 ? 4 : 0)),
                    (uint8_t)(a->script_btns & 4 ? 1 : 0));
    a->trace_char = 0;
    if (a->script_char_new) {                       /* STICK INT 9 kbd_scan_to_ascii -> FF29 */
        a->sh.town.last_ascii = a->trace_char = a->script_char;
        a->script_char_new = 0;
    }
}

/* Run one queued save/load at the true end of a frame.  `frame` is the trace
 * boundary the state is the boundary of (or the engine's frame counter when not
 * tracing).  Returns 0 on success. */
static int state_execute(App *a, Shell *s, int kind, int slot, unsigned frame)
{
    char path[1200];
    if (statekeys_path(&a->sk, slot, path, sizeof path) != 0) {
        statekeys_osd(&a->sk, "NO STATE DIRECTORY");
        a->sk.refused++;
        return -1;
    }
    if (kind == STATE_REQ_SAVE) {
        unsigned rng = a->sk.rng_set ? a->sk.rng : s->g.rng_calls;
        if (savestate_save(s, path, frame, rng) == 0) {
            statekeys_osd(&a->sk, slot < 0 ? "SAVED QUICK SAVE" : "SAVED SLOT %d", slot);
            a->sk.saved++;
            fprintf(stderr, "[state] saved %s (frame %u)\n", path, frame);
            return 0;
        }
        statekeys_osd(&a->sk, "CANNOT SAVE HERE");
        a->sk.refused++;
        return -1;
    }
    SavestateMeta meta;
    if (savestate_load(s, path, &meta) == 0) {
        a->sk.last_rng = meta.rng_calls;
        /* the score's position is not part of the state: restart the one the
         * loaded map or town names, so the music agrees with the picture again */
        audio_music_stop();
        int idx = s->in_town ? s->town.map->music : (int)((s->g.map->lvl_flags >> 1) & 0x0F);
        audio_music(idx);
        statekeys_osd(&a->sk, slot < 0 ? "LOADED QUICK SAVE" : "LOADED SLOT %d", slot);
        a->sk.loaded++;
        fprintf(stderr, "[state] loaded %s (frame %u)\n", path, meta.frame);
        return 0;
    }
    /* tell "there is no such slot" apart from "the file is not a state we can
     * read", so the OSD says which */
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); statekeys_osd(&a->sk, "SAVE INCOMPATIBLE"); }
    else statekeys_osd(&a->sk, slot < 0 ? "NO QUICK SAVE" : "NO SAVE IN SLOT %d", slot);
    a->sk.refused++;
    return -1;
}

/* shell.frame_done (#52): the frame whose boundary was N has fully run, so the
 * engine is at a resumable point.  Step 1's --state-save-at blob is written
 * here, and so is any queued interactive save/load (step 2). */
static void state_frame_done(Shell *s)
{
    App *a = s->user;
    if (a->rest.apply) restore_commit(&a->rest, s);     /* #42: F7's accepted name -> the town it names */
    if (a->state_save && !a->state_save_done && a->state_save_pending) {
        a->state_save_pending = 0;
        if (a->trace_n != a->state_save_at + 1) {       /* the frame opened a blocking screen (a shop/status poll): not resumable here */
            fprintf(stderr, "[state] frame %u opened a blocking screen: not saved\n", a->state_save_at);
        } else {
            a->state_save_done = 1;
            unsigned n = a->state_save_at;              /* the boundary just traced */
            if (savestate_save(s, a->state_save, n, a->state_save_rng) == 0)
                fprintf(stderr, "[state] saved frame %u -> %s\n", n, a->state_save);
            else
                fprintf(stderr, "[state] frame %u not saved\n", n);
        }
    }
    if (a->sk.q_n) {
        int any_load = 0;
        unsigned frame = a->trace_f ? a->trace_n - 1
                       : (s->in_town ? s->town.frame_no : s->g.frame_no);
        for (int i = 0; i < a->sk.q_n; i++) {
            if (state_execute(a, s, a->sk.q_kind[i], a->sk.q_slot[i], frame) == 0
                && a->sk.q_kind[i] == STATE_REQ_LOAD)
                any_load = 1;
        }
        a->sk.q_n = 0;
        a->sk.rng_set = 0;
        if (any_load && a->trace_f) {
            /* the boundary already applied the next frame's script token to the
             * pre-load state; re-apply it to the loaded state, and rebase the
             * RNG delta on the loaded state's own counter */
            a->rng_mark = a->sk.last_rng;
            trace_set_input(a, a->script_dirs,
                            (uint8_t)((a->script_btns & 3) | (a->script_btns & 8 ? 4 : 0)),
                            (uint8_t)(a->script_btns & 4 ? 1 : 0));
            if (a->trace_char) a->sh.town.last_ascii = a->trace_char;
        }
    }
    /* #126: the cavern's ring follows the request at once, here at the frame boundary (the point a state load
     * resumes from): after a state load that kept another E (a state saved with the wide view off, or before it
     * existed, is E 0) and after W pressed mid-cavern.  game_wide_sync re-lays the live state out (physics.c
     * game_relayout); the engine's own paths ask for E 0 and run E 0, so they never get here with a change. */
    if (!a->trace_f && !s->in_town && game_wide_sync(&s->g)) {
        fprintf(stderr, "[video] wide: the cavern's ring is now %d columns (E %d)\n", ring_w(&s->g), ring_extra(&s->g));
        smooth_reset(&a->sm);
        a->wide_dirty = 1;
    }
}

/* `site`: "717F" / "68ED" for the frame boundaries, else a wait loop's poll
 * site (docs/HARNESS.md §1); `t` NULL = fight.bin's field set */
static void trace_boundary_at(App *a, Game *g, Town *t, const char *site)
{
    if (a->trace_done) return;
    /* --state-save-at: mark boundary N.  The blob is written by frame_done,
     * once this frame's post-boundary tail has run, so the shell is at a point
     * a fresh game_step can resume from; the trace delta base is the RNG
     * counter as this boundary saw it.  Only a plain 717F/68ED frame, not a
     * dialogue/shop/status poll, is eligible. */
    if (a->state_save && !a->state_save_done && !a->state_save_pending && a->trace_n == a->state_save_at) {
        int clean = (strcmp(site, "717F") == 0 || strcmp(site, "68ED") == 0)
                    && !(t && (t->dlg.active || t->status || t->shop))
                    && !g->status && !g->tear;
        if (!clean)
            fprintf(stderr, "[state] frame %u (%s): not a plain frame boundary, not saved\n", a->trace_n, site);
        else { a->state_save_pending = 1; a->state_save_rng = g->rng_calls; }
    }
    wait_reset();                                   /* any boundary restarts the wait-loop clock */
    if (a->trace_n == 0) { g->rng = 0; a->rng_mark = g->rng_calls; }    /* HARNESS §3: seed 0 */
    char in[12];
    if (t) trace_input_token(in, t->dirs, t->buttons, t->menu_key);
    else   trace_input_token(in, g->dirs, g->buttons, g->menu_key);
    if (a->trace_char) {                            /* a 'C token's key: "'A", "'<" */
        size_t n = in[0] == '.' ? 0 : strlen(in);
        in[n] = '\''; in[n + 1] = a->trace_char == 0x08 ? '<' : (char)a->trace_char; in[n + 2] = 0;
    }
    unsigned k = g->rng_calls - a->rng_mark;
    a->rng_mark = g->rng_calls;
    /* #52 step 2: fire any --state-inject events scheduled for this boundary
     * (the headless key path), then record the RNG base the queued request will
     * save with -- the same value a keyboard press seen this frame gets. */
    for (int i = 0; i < a->n_st_ev; i++)
        if (a->st_ev[i].frame == a->trace_n)
            statekeys_queue(&a->sk, a->st_ev[i].kind, a->st_ev[i].slot);
    if (a->sk.q_n && !a->sk.rng_set) { a->sk.rng = g->rng_calls; a->sk.rng_set = 1; }
    trace_write_frame(a->trace_f, a->trace_n, site, k, in, g, t);
    if (a->png_every && a->trace_n % a->png_every == 0) {
        char path[1100];
        snprintf(path, sizeof path, "%s/frame_%05u.png", a->trace_dir, a->trace_n);
        /* the screen at 717F holds the blade gfmcga drew at 7147, frame
         * [FF46]-1; attack_var has been stepped past it since (combat.c) */
        int sw = !t && g->attacking && g->attack_var;
        if (sw) g->attack_var--;
        if (t) fb_town(a, t); else fb_fight(a, g);   /* render.c draws the background from bg_ring (302C's 3159 cells) */
        if (sw) g->attack_var++;
        fb_write_png(a, path);
    }
    a->trace_n++;
    a->trace_idle = 0;
    harness_advance(a);
}
static void trace_fight_end(Game *g) { trace_boundary_at(app_of(g->user), g, NULL, "717F"); }
static void trace_town_end(Town *t)  { trace_boundary_at(app_of(t->user), t->g, t, "68ED"); }
/* a wait-loop boundary (town.h wait_poll): shops, menus, the status screen */
static void trace_wait(Game *g, Town *t, const char *site) { trace_boundary_at(app_of(g->user), g, t, site); }

/* ------------------------------------------------------------- cutscenes */
/* opdemo / enddemo own the frame loop exactly as the shops do; this is their
 * `present`.  They draw into their own 320x200 buffer with their own 256-entry
 * DAC, so the conversion to RGB goes through gd_to_rgb, not render_to_rgb. */
static void cutscene_present(Cutscene *c)
{
    App *a = c->user;
    YIELD_TEST(a);
    static uint8_t rgb[VIDEO_MAX_W * VIDEO_MAX_H * 3];
    int vw, vh;
    cutscene_size(c, &vw, &vh);
    audio_advance_ms(CS_FRAME_MS);
    a->restore_req = 0; a->speed_req = 0;   /* no F7 / F9 in a cutscene */
    if (a->shot_path && c->frames == a->shot_frame) {
        cutscene_to_rgb(c, rgb);
        if (png_write_rgb(a->shot_path, rgb, vw, vh)) fprintf(stderr, "cannot write %s\n", a->shot_path);
        else fprintf(stderr, "wrote %s (cutscene act %d, frame %u, beat %d)\n",
                     a->shot_path, c->act, c->frames, c->beat);
    }
    if (a->headless && a->cs.boundary) return;      /* --trace: the harness tokens are taken at the boundaries */
    if (a->headless) {
        /* --script drives the two abort keys: any X / E / Space token aborts
         * the act, exactly as [FF1D] / [FF29] do */
        c->key = 0;
        if (script_next(a)) c->key = (uint8_t)((a->script_btns & (1 | 4)) ? 1 : 0);
        if (a->quit) c->quit = 1;
        return;
    }
#ifdef HAVE_SDL
    cutscene_to_rgb(c, rgb);
    tex_upload(a, rgb, vw, vh);
    present_frame(a, vw, vh);
    static Uint64 next = 0;
    Uint64 now = SDL_GetPerformanceCounter(), freq = SDL_GetPerformanceFrequency();
    next = frame_clock_base(a, &next);   /* #156: as the game's frames: no fast-forward debt, a new start when it begins or ends */
    next += (Uint64)(frame_period_ms(a, CS_FRAME_MS) / 1000.0 * (double)freq);
#ifdef __EMSCRIPTEN__
    int slept = 0;
#endif
    for (;;) {
        pump_events(a, NULL);
        /* Esc skips the rest of the cutscene; it used to quit the game, which
         * is a harsh answer to "I have seen the intro".  Closing the window
         * still quits.  Space / Return skip a single act, as opdemo does. */
        if (a->esc_edge) { a->esc_edge = 0; c->quit = 1; }
        if (a->quit) c->quit = 1;
        now = SDL_GetPerformanceCounter();
        if (now >= next || a->quit || c->quit) break;
        Uint64 rem = (next - now) * 1000 / freq;
#ifdef __EMSCRIPTEN__
        slept = 1;
        emscripten_sleep((unsigned)(rem ? rem : 1));    /* see frame_wait */
#else
        SDL_Delay(rem > 2 ? 1 : 0);
#endif
    }
#ifdef __EMSCRIPTEN__
    if (!slept) emscripten_sleep(0);        /* ASYNCIFY: yield to the browser (see frame_wait) */
#endif
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    /* #154: under Modern UI / Modern controls any pad button or touch (a tap anywhere) skips the act too, as Space does */
    int any = (a->modern_ui || a->modern_ctl) && a->any_press;
    a->any_press = 0;
    c->key = (uint8_t)(k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER] || any);
#endif
}

/* --trace inside the ending (#113): a wait ran to its end.  Same bookkeeping as
 * trace_boundary_at without the game's fields (the cutscene has none): the
 * line, the picture, then the next token-frame of the script. */
static void cutscene_boundary(Cutscene *c)
{
    App *a = c->user;
    if (!a->trace_f || a->trace_done) return;
    Town *t = &a->sh.town;
    char in[12];
    trace_input_token(in, t->dirs, t->buttons, t->menu_key);
    if (a->trace_char) {
        size_t n = in[0] == '.' ? 0 : strlen(in);
        in[n] = '\''; in[n + 1] = a->trace_char == 0x08 ? '<' : (char)a->trace_char; in[n + 2] = 0;
    }
    trace_write_site(a->trace_f, a->trace_n, a->ending ? "end:wait" : "intro:wait", 0, in);
    if (a->png_every && a->trace_n % a->png_every == 0) {
        static uint8_t rgb[VIDEO_MAX_W * VIDEO_MAX_H * 3];
        int vw, vh;
        cutscene_size(c, &vw, &vh);
        char path[1100];
        snprintf(path, sizeof path, "%s/frame_%05u.png", a->trace_dir, a->trace_n);
        cutscene_to_rgb(c, rgb);
        if (png_write_rgb(path, rgb, vw, vh)) fprintf(stderr, "cannot write %s\n", path);
    }
    a->trace_n++;
    harness_advance(a);
    if (a->trace_done) c->quit = 1;
}

/* GAME.BIN at boot with no command-line argument: `jmp [0x6002]` into opdemo,
 * which hands back with AX = 0xFFFF when the demo has run (opdemo 6A41). */
static int run_cutscenes(App *a, const char *dir)
{
    if (cutscene_init(&a->cs, dir, &a->sh.tfont)) {
        fprintf(stderr, "cannot load gdmcga (ZELRES1[5]): no intro\n");
        return -1;
    }
    if (cutscene_set_video(&a->cs, a->video))
        fprintf(stderr, "cannot read the %s gd tables: the cutscenes stay MCGA\n", video_mode_name(a->video));
    a->cs.user = a; a->cs.present = cutscene_present;
    a->cs.max_frames = a->cs_frames;
    if (a->trace_f && (a->ending || !a->intro_act)) a->cs.boundary = cutscene_boundary;   /* the ending (#113), the opening (#34) */
    if (a->ending) cutscene_ending(&a->cs);
    else if (a->intro_act) {
        size_t len = 0;
        free(a->cs.img);
        a->cs.img = sar_load(dir, 0, 0, 1, &len);       /* ZELRES1[0] opdemo */
        a->cs.imglen = len;
        if (a->cs.img) {
            if (a->intro_act == 1) cutscene_act1(&a->cs);
            else if (a->intro_act == 2) cutscene_act2(&a->cs);
            else cutscene_act3(&a->cs);
        }
        audio_music_stop();
    } else cutscene_intro(&a->cs);
    fprintf(stderr, "[intro] %u frames\n", a->cs.frames);
    cutscene_free(&a->cs);
    return 0;
}

/* ------------------------------------------------ a shop's real-time clock (#133) */
/* The shops run on the 236.7 Hz ISR tick, whatever [FF33] says (the glyph wait is 6 ticks, the portraits'
 * thresholds are in ticks): 20 ticks are 84.5 ms at every speed, so the shop's frame is not frame_ms.
 * shop_pace waits until the real time of shop tick `n` (Shop.tick_n) -- the boundary present (town_present)
 * and every picture / effect between boundaries (SIDE_SHOW) call it, in tick order, and nothing else
 * sleeps, so a picture is on screen at the tick it was drawn at.  A clock that is more than two frames
 * behind (a dissolve, a pause, a stall, a new shop) starts again from now. */
#ifdef HAVE_SDL
#define SHOP_TICKS_FRAME 20
/* #148 --fast-talk, real time only (trace and headless never get here): what the shop is doing now decides how fast
 * its ticks go by.  The engine runs every tick and every boundary exactly as without it -- the [A002] hook, its
 * krn_random calls (the portraits' blinks), [FF50], the trace's frame count -- only the waits between them shrink.
 *   0  as the original: the toggle is off, or a loop is waiting for the player's keys (Shop.in_input: 71DF, 7344,
 *      the bank's and the sage's entries), whose cursor slides and key repeats keep their speed;
 *   1  the printer 706C outside any key wait (Shop.in_text): FAST_TEXT_MULT times faster.  It still types: every
 *      glyph is drawn at its own tick (a picture goes out at most once a display refresh, fast_pic) and every
 *      glyph's blip is played, spaced FAST_TEXT_GAP sound-driver ticks apart (audio_sfx_pace, #155);
 *   2  the shop's other waits (walk-ins, the inn's night, the smith, the bank, the coin count, the pauses between
 *      lines): FAST_TALK_MULT times faster.  The dissolves ([2040], town_present) go that much faster too.
 * #155: the glyph wait is 6 ticks; at 3x a glyph is 2 ticks (8.5 ms, ~118 a second).  The blip (effect 05) lasts
 * longer than that -- AdLib keys its note for 17 ticks, the speaker sounds for 4 -- and a request on a sounding
 * blip does not start a new one (the OPL2 sees no new key-on), so the letters merged into one tone.  The sound
 * driver now cuts the blip one tick before the next starts (audio.c sfx_queue_tick): 2 ticks is the fastest rate
 * that leaves a tick of silence between two letters, so 3x is the most this can go and still be heard per letter. */
#define FAST_TALK_MULT 4
#define FAST_TEXT_MULT 3
#define FAST_TEXT_GAP  (6 / FAST_TEXT_MULT)     /* sound-driver ticks between two glyphs' blips */
static int fast_phase(const App *a, const Town *t)
{
    if (!a->fast_talk || !t->shop || t->shop->in_input) return 0;
    return t->shop->in_text ? 1 : 2;
}
static void shop_clock_now(App *a, unsigned n) { a->sp_b = SDL_GetPerformanceCounter(); a->sp_n = n; }
static void shop_pace(App *a, Town *t, unsigned n)
{
    const int ph = fast_phase(a, t);
    audio_sfx_pace(ph == 1 ? FAST_TEXT_GAP : 0);   /* #155: this phase's blips (shop_between plays them right after) */
    /* the rate the shop's ticks go by: the --fast-talk phase times fast-forward.  #156: a new rate counts from here.
     * Fast-forward used to be left out: the clock taken during a hold ran on at the normal tick when it ended, so
     * the ticks run 6x as fast were owed again at 1x -- 5 s of fast-forward in a shop stalled it for 20 s. */
    int rate = (ph == 1 ? FAST_TEXT_MULT : ph == 2 ? FAST_TALK_MULT : 1) * (a->turbo ? TURBO_MULT : 1);
    if (rate != a->sp_rate) { if (a->sp_rate) shop_clock_now(a, n); a->sp_rate = rate; }
    Uint64 freq = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    double tick = SPEED_FRAME_MS(SPEED_DEFAULT) / SHOP_TICKS_FRAME / rate / 1000.0 * (double)freq;
    if (n < a->sp_n || (double)now > (double)a->sp_b + (double)(n - a->sp_n) * tick + 2 * SHOP_TICKS_FRAME * tick) { a->sp_b = now; a->sp_n = n; }
    Uint64 stop = a->sp_b + (Uint64)((double)(n - a->sp_n) * tick), nx = now;
    frame_wait_to(a, t->g, &nx, &stop);
}
#endif

/* ---------------------------------------------------- side pictures (#119) */
/* A loop of the original that waits (timer or CPU delay) and draws without a trace boundary.  With --trace
 * --png-every the screen goes to side_<next boundary>_<k>_<tag>.png, named as the oracle names it
 * (zel_oracle.cpp side_check); in real time it is shown for `ms`.  a->fb holds the screen. */
static void side_show(App *a, const char *tag, unsigned ms)
{
    if (a->trace_f) {
        if (a->png_every && !a->trace_done) {      /* the oracle stops at its last boundary; so does the picture list */
            char path[1100];
            snprintf(path, sizeof path, "%s/side_%05u_%03u_%s.png", a->trace_dir, a->trace_n, a->side_n++, tag);
            fb_write_png(a, path);
        }
        return;
    }
#ifdef HAVE_SDL
    if (a->headless || !ms) return;
    int vw, vh;
    const uint8_t *rgb = video_out(a, &vw, &vh);
    tex_upload(a, rgb, vw, vh);
    present_frame(a, vw, vh);
    Uint32 until = SDL_GetTicks() + ms;
    while (!a->quit && SDL_GetTicks() < until) {
        pump_events(a, NULL);
#ifdef __EMSCRIPTEN__
        emscripten_sleep(1);
#else
        SDL_Delay(2);
#endif
    }
#else
    (void)tag; (void)ms;
#endif
}

static void burst_wait(void *u)
{
    App *a = u;
    side_show(a, "w4471", (unsigned)(a->speed / 2 + 1) * 1000 / 237);
}

static void side_fight(Game *g, int kind, unsigned arg, unsigned ticks)
{
    App *a = app_of(g->user);
    if (kind == SIDE_SNAP) { fb_fight(a, g); memcpy(a->side_snap, a->fb, sizeof a->fb); g->old_screen = a->side_snap; return; }
    if (!a->trace_f && a->headless) return;
    if (kind == SIDE_FADEIN) {                  /* 4192: 8 passes, 0x10 ticks each, over the card the flashes left up / the old screen */
        if (arg == 0x739A) memcpy(a->fb, a->side_snap, sizeof a->fb);
        else { g->fade_card = 1; fb_fight(a, g); g->fade_card = 0; }
        for (int c = 8; c >= 1; c--) {
            render_fadein_pass(a->fb, g, c);
            side_show(a, "w41D9", 16 * 1000 / 237);
        }
        return;
    }
    if (kind == SIDE_BURST) {                   /* 42F7: over the screen SIDE_SNAP kept; each rectangle shown for its [FF33]/2+1 ticks */
        memcpy(a->fb, a->side_snap, sizeof a->fb);
        render_burst(a->fb, g, burst_wait, a);
        return;
    }
    fb_fight(a, g);
    char tag[24];
    if (kind == SIDE_WAIT) { snprintf(tag, sizeof tag, "w%04X", arg); side_show(a, tag, ticks * 1000 / 237); }
}
static void side_town(Town *t, int kind, unsigned arg, unsigned ticks)
{
    App *a = app_of(t->user);
    if (kind == SIDE_SHOW) {                    /* #133: a picture / effect of the shop at tick `arg`, in real time only */
#ifdef HAVE_SDL
        if (a->trace_f || a->headless || !t->shop || t->status || t->dsv_pic || t->dissolve) return;
        shop_pace(a, t, arg);
        if (a->quit) return;
        lat_log("G %u %d %d", arg, fast_phase(a, t), t->g->sfx_request);   /* #156 test hook: a shop picture / effect, its tick */
        a->scene = 0;
        a->fast_pic = fast_phase(a, t) == 1;     /* #155: the printer's glyph: into the texture, out at the next refresh */
        town_draw(a, t, NULL);
        a->fast_pic = 0;
#endif
        return;
    }
    if (!a->trace_f && a->headless) return;
    fb_town(a, t);
    char tag[24];
    if (kind == SIDE_WAIT) { snprintf(tag, sizeof tag, "w%04X", arg); side_show(a, tag, ticks * 1000 / 237); }
}

#ifdef HAVE_SDL
/* The cavern picture: the frame, HUD and every layer, uploaded and presented.  Called once per
 * game step, and, in smooth mode, again between steps with `so` set to the slide still to go. */
/* Is this cavern frame drawn in the wide view?  Only a plain cavern frame in the MCGA driver, and never on
 * the engine's own paths (trace, headless: cavern_draw is not reached from them at all). */
static int wide_now(const App *a, const Game *g)
{
    return a->wide && a->video == VID_MCGA && !a->headless && !a->trace_f && g->map && g->map->width >= ring_w(g) &&
           render_wide_ok(g);
}

/* The columns of a wide view that are past the ring are scenery only: nothing in them is simulated, so no enemy,
 * shot or lift appears there.  They are drawn a quarter darker, so the edge of the live world can be seen.  With
 * the wide simulation (#126 step 5) the ring covers the whole view and nothing is shaded; only a map that takes a
 * smaller E (MP84, MP62), or a cavern whose ring has not followed W yet (paused), still has some. */
#define SCENERY_SHADE_NUM 3     /* ...x 3/4 */
static void shade_scenery(const Game *g, uint8_t *rgb, int w, const RenderView *rv)
{
    int x0, x1, y0, y1;
    render_live_span(g, rv, &x0, &x1, &y0, &y1);
    const int px0 = PF_X, px1 = w - PF_X;             /* the playfield, between the stone sides */
    if (x0 <= px0 && x1 >= px1) return;
    for (int y = y0; y < y1; y++)
        for (int x = px0; x < px1; x++) {
            if (x >= x0 && x < x1) { x = x1 - 1; continue; }
            uint8_t *p = rgb + ((size_t)y * w + x) * 3;
            p[0] = (uint8_t)(p[0] * SCENERY_SHADE_NUM / 4); p[1] = (uint8_t)(p[1] * SCENERY_SHADE_NUM / 4); p[2] = (uint8_t)(p[2] * SCENERY_SHADE_NUM / 4);
        }
}

/* The wide cavern picture at zoom level `zoom`, as RGB: the playfield (render_frame_view) with the HUD band
 * copied in and the scenery columns shaded.  Returns the RGB buffer (static) and its size. */
static const uint8_t *wide_compose(App *a, Game *g, const SmoothOfs *so, int zoom, int *pw, int *ph)
{
    /* The playfield, with the live ring columns beyond the screen on each side, is drawn straight into the
     * wide screen (render_frame_view); the HUD, item slots and Tear icons are drawn by their own code in
     * the 320-wide screen and their band is copied across, centred (docs/WIDESCREEN.md 4.2). */
    static uint8_t rgb[RENDER_WIDE_MAX_W * RENDER_WIDE_MAX_H * 3];
    RenderView rv = render_zoom_view(zoom);
    /* a map too narrow to show the zoom-out 2 columns without repeating itself is shown one level in */
    if (rv.lo + rv.hi + SCREEN_COLS > g->map->width) rv = render_zoom_view(ZOOM_OUT1);
    const int w = render_view_width(&rv), h = render_view_height(&rv);
    render_set_smooth(so);
    render_frame_view(a->wfb, g, &a->sh.hero, &rv);
    render_set_smooth(NULL);
    render_screen_frame(a->fb, g->screen, 0, PF_Y);                 /* the Tear row sits on the strip above the playfield */
    render_hud(a->fb, g, &a->sh.font, &a->sh.tfont, map_place_record(g->map));
    itemp_hud(a->fb, &a->sh.pics, &a->sh.tfont, g);
    tear_draw_slots(a->fb, g, &a->sh.tear_art);
    render_wide_hud(a->wfb, w, h, a->fb);
    video_mcga_n_to_rgb(a->wfb, w * h, rgb);
    shade_scenery(g, rgb, w, &rv);
    *pw = w; *ph = h;
    return rgb;
}

/* #143 split step (opt-in, presentation only).  The DOSBox builds show a step in two updates, because the scanout
 * samples VGA memory while the original is still drawing it: first mostly the scrolled scenery, then, a refresh or two
 * later, the hero, the enemies and the shots.  The decomp's step is one finished picture.  With the split on, a step
 * goes out as two pictures one display refresh apart:
 *   1. the new step's scenery (tiles, fixtures, HUD; render_set_bg_only / town_set_bg_only) with the PREVIOUS picture's
 *      sprites kept where they were (every pixel where the previous picture differs from its own scenery pass), so
 *      nothing blinks out for a refresh; what is missing is only the step's new sprite positions;
 *   2. the whole step, from frame_wait_to, one refresh later (a->split_pend).
 * Both passes draw into the front end's own a->fb / a->wfb, never the engine's: cavern_draw and town_draw are not
 * reached from --trace, --headless or make verify.  The scenery pass stops before the message box, so it writes
 * nothing into the Game (msg_bg) either.  The buffers hold RGB of the last picture and of its scenery pass. */
#define SPLIT_PX (VIDEO_MAX_W * VIDEO_MAX_H > RENDER_WIDE_MAX_W * RENDER_WIDE_MAX_H ? VIDEO_MAX_W * VIDEO_MAX_H \
                                                                                   : RENDER_WIDE_MAX_W * RENDER_WIDE_MAX_H)
static struct { uint8_t *bg, *pbg, *pfull, *part; int w, h, ok, kind; } sb;   /* kind: what stored them (1 sprites: pbg too, 2 wipe) */
static int split_alloc(void)
{
    if (!sb.bg) {
        size_t n = (size_t)SPLIT_PX * 3;
        uint8_t *m = malloc(n * 4);
        if (!m) return 0;
        sb.bg = m; sb.pbg = m + n; sb.pfull = m + 2 * n; sb.part = m + 3 * n;
    }
    return 1;
}
/* A plain cavern frame, the only kind that is split (no menu, cutscene, dissolve, card or walk-in) */
static int split_scene(const Game *g)
{
    return !g->status && !g->tear && !g->dsv_pic && !g->walk_in && !g->encounter_frames && !g->fade_card && !g->dissolve;
}
/* Should the picture this step is about to draw go out in two?  `span_ms` is how long it stays up (the whole step, or
 * half of it for the swing's first picture): the second part needs a refresh, and a refresh after it to spare. */
static int split_wanted(const App *a, double span_ms)
{
    return a->split && a->ren && !a->headless && !a->trace_f && !a->turbo && !a->paused && !a->mv_open && !a->sm_live &&
           a->disp_ms > 0 && span_ms >= 2 * a->disp_ms + 1.0;
}
/* #161 the wipe split (split_step=2), the DOSBox builds' bottom-first tear: the first picture is the PREVIOUS one with
 * the new step's picture in a band at the bottom of the playfield (x0..x1, y0..y1 in the picture's pixels); its height,
 * 25..75 % of the playfield, comes from the step's number (smooth_wipe_rows), so a run is reproducible.  The HUD and the
 * rows above the band are the previous picture's; the whole step follows a refresh later, as in the sprites split. */
typedef struct SplitWipe { int x0, x1, y0, y1; uint32_t step; } SplitWipe;
/* the playfield of a 320-wide frame (cavern or town) in a picture of w x h made by the video driver */
static SplitWipe wipe_rect(int w, int h, uint32_t step)
{
    SplitWipe r = { PF_X * w / FB_W, (PF_X + PF_W) * w / FB_W, PF_Y * h / FB_H, (PF_Y + PF_H) * h / FB_H, step };
    return r;
}
/* Present a picture: `full` is the whole picture (w x h RGB), sb.bg its scenery pass when `have_bg`; `wp` the wipe's band
 * (split_step=2) or NULL. */
static void split_out(App *a, const uint8_t *full, int w, int h, int have_bg, const SplitWipe *wp)
{
    const size_t n = (size_t)w * h * 3;
    int two = a->split_now && (have_bg || wp) && sb.ok && sb.w == w && sb.h == h && (wp || sb.kind == 1);
    a->split_now = 0;
    a->force_draw = 1;
    a->zoomable = 1;                                    /* the stone frame is on screen: Z can crop it */
    if (two) {
        if (wp) {
            const int band = smooth_wipe_rows(wp->step, wp->y1 - wp->y0), cut = wp->y1 - band;
            memcpy(sb.part, sb.pfull, n);
            for (int y = cut; y < wp->y1 && y < h; y++)
                memcpy(sb.part + ((size_t)y * w + wp->x0) * 3, full + ((size_t)y * w + wp->x0) * 3, (size_t)(wp->x1 - wp->x0) * 3);
            if (a->smlog) fprintf(stderr, "SM W %.3f %u band=%d of %d rows\n", lat_now(), wp->step, band, wp->y1 - wp->y0);
        } else
        for (size_t i = 0; i < n; i += 3) {
            const uint8_t *src = (sb.pfull[i] != sb.pbg[i] || sb.pfull[i + 1] != sb.pbg[i + 1] || sb.pfull[i + 2] != sb.pbg[i + 2])
                               ? sb.pfull + i : sb.bg + i;
            sb.part[i] = src[0]; sb.part[i + 1] = src[1]; sb.part[i + 2] = src[2];
        }
        tex_upload(a, sb.part, w, h);
        pres_kind = '1';
        present_frame(a, w, h);
        tex_upload(a, full, w, h);                      /* the second picture waits in the texture for frame_wait_to */
        a->split_pend = 1;
    } else if (a->fast_pic && a->disp_ms > 0) {
        /* #155: the fast printer's glyphs come faster than a display refreshes (2 ticks, 8.5 ms): the picture waits in
         * the texture and frame_wait_to puts it up once a refresh has passed since the last one, so vsync never
         * holds the printer back and the last glyphs of a page are up within a refresh */
        tex_upload(a, full, w, h);
        a->pf_w = w; a->pf_h = h; a->pf_zoom = 1;
        a->force_draw = 0;
        a->pic_pend = 1;
    } else {
        tex_upload(a, full, w, h);
        present_frame(a, w, h);
    }
    a->zoomable = 0;
    if (have_bg) { memcpy(sb.pfull, full, n); memcpy(sb.pbg, sb.bg, n); sb.w = w; sb.h = h; sb.ok = 1; sb.kind = 1; }
    else if (wp) { memcpy(sb.pfull, full, n); sb.w = w; sb.h = h; sb.ok = 1; sb.kind = 2; }   /* the wipe needs only the last picture */
    else sb.ok = 0;
}

static void cavern_draw(App *a, Game *g, const SmoothOfs *so)
{
    a->sm_drawn_ts = vs_slot(a);
    /* split step: the scenery pass first (not for an in-between smooth picture: the split is off while a step slides) */
    const int rec = a->split == SPLIT_SPRITES && a->disp_ms > 0 && !(so && so->active) && split_scene(g) && split_alloc();
    const int wipe = a->split == SPLIT_WIPE && a->disp_ms > 0 && !(so && so->active) && split_scene(g) && split_alloc();   /* #161 */
    if (wide_now(a, g)) {
        int w, h;
        if (rec) {
            render_set_bg_only(1);
            const uint8_t *bg = wide_compose(a, g, NULL, a->zoom, &w, &h);
            render_set_bg_only(0);
            memcpy(sb.bg, bg, (size_t)w * h * 3);
        }
        const uint8_t *rgb = wide_compose(a, g, so, a->zoom, &w, &h);
        /* the wide view's playfield: between the stone sides, from the strip to the HUD band (taller at the zoom-outs) */
        SplitWipe wr = { PF_X, w - PF_X, PF_Y, h - (FB_H - PF_Y - PF_H), g->frame_no };
        split_out(a, rgb, w, h, rec, wipe ? &wr : NULL);
        a->wide_dirty = 0;
        return;
    }
    int vw, vh;
    if (rec) {
        render_set_bg_only(1);
        render_frame(a->fb, g, &a->sh.hero);
        render_set_bg_only(0);
        render_hud(a->fb, g, &a->sh.font, &a->sh.tfont, map_place_record(g->map));
        itemp_hud(a->fb, &a->sh.pics, &a->sh.tfont, g);
        tear_draw_slots(a->fb, g, &a->sh.tear_art);
        const uint8_t *bg = video_out(a, &vw, &vh);
        memcpy(sb.bg, bg, (size_t)vw * vh * 3);
    }
    if (g->status) memcpy(a->fb, status_framebuffer(g->status), FB_W * FB_H);
    else if (g->tear) memcpy(a->fb, tear_framebuffer(g->tear), FB_W * FB_H);
    else {
        render_set_smooth(so);
        render_frame(a->fb, g, &a->sh.hero);
        render_set_smooth(NULL);
    }
    render_hud(a->fb, g, &a->sh.font, &a->sh.tfont, map_place_record(g->map));
    itemp_hud(a->fb, &a->sh.pics, &a->sh.tfont, g);
    if (!g->tear) tear_draw_slots(a->fb, g, &a->sh.tear_art);   /* GAME.BIN A18E -> A3A5 */
    const uint8_t *rgb = video_out(a, &vw, &vh);
    SplitWipe wr = wipe_rect(vw, vh, g->frame_no);
    split_out(a, rgb, vw, vh, rec, wipe ? &wr : NULL);
}

/* The town picture: the frame, HUD and every layer, uploaded and presented (like cavern_draw). */
static void town_draw(App *a, Town *t, const SmoothOfs *so)
{
    a->sm_drawn_ts = vs_slot(a);
    /* split step (#143): the street's scenery pass first, as in cavern_draw */
    const int plain = a->disp_ms > 0 && !(so && so->active) && !t->status && !t->shop && !t->dsv_pic && !t->dissolve;
    const int rec = a->split == SPLIT_SPRITES && plain && split_alloc();
    const int wipe = a->split == SPLIT_WIPE && plain && split_alloc();           /* #161 */
    int vw, vh;
    if (rec) {
        town_set_bg_only(1);
        town_render(a->fb, t);
        town_set_bg_only(0);
        render_hud(a->fb, t->g, &a->sh.font, &a->sh.tfont, town_place_record(t->map));
        itemp_hud(a->fb, &a->sh.pics, &a->sh.tfont, t->g);
        tear_draw_slots(a->fb, t->g, &a->sh.tear_art);
        const uint8_t *bg = video_out(a, &vw, &vh);
        memcpy(sb.bg, bg, (size_t)vw * vh * 3);
    }
    if (t->status) memcpy(a->fb, status_framebuffer(t->status), FB_W * FB_H);
    else if (t->shop) memcpy(a->fb, shop_framebuffer(t->shop), FB_W * FB_H);
    else {
        town_set_smooth(so);
        town_render(a->fb, t);
        town_set_smooth(NULL);
    }
    render_hud(a->fb, t->g, &a->sh.font, &a->sh.tfont, town_place_record(t->map));
    itemp_hud(a->fb, &a->sh.pics, &a->sh.tfont, t->g);
    tear_draw_slots(a->fb, t->g, &a->sh.tear_art);
    const uint8_t *rgb = video_out(a, &vw, &vh);
    SplitWipe wr = wipe_rect(vw, vh, t->frame_no);
    split_out(a, rgb, vw, vh, rec, wipe ? &wr : NULL);
}
#endif

/* The swing's first-step picture (sword-frame): gfmcga 3E34 runs twice a frame, at 7047 and, after the half-way wait
 * (712D, 2*speed ticks), at 7147, with 7136 erasing the blade in between.  So while the blade is out the screen shows
 * the first step's blade from 7047 to 712D and the second's from 7147 to the end of the frame, half a frame each; the
 * 717F boundary only ever holds the second.  The oracle writes the first as side_*_w712D.png (zel_oracle.cpp
 * side_check: [FF43] set at 712D); a frame with the blade out presents it here, for the first half, first. */
static int mid_wanted(const Game *g)
{
    return g->attacking && !g->status && !g->tear && !g->dsv_pic && !g->walk_in && !g->encounter_frames &&
           !g->fade_card && !g->dissolve;
}

static void present(Game *g)
{
    App *a = app_of(g->user);
    YIELD_TEST(a);
    a->sk_combo = 0;                    /* a stale save/load combo must not suppress input */
    statekeys_osd_tick(&a->sk);
    audio_advance_ms(a->frame_ms);
    if (a->speed_req) speed_modal(a, g, NULL);          /* kernel [114] at fight.bin 715F */
    if (a->restore_req) restore_modal(a, g, NULL);          /* kernel [11E] at fight.bin 716E */
    if (a->verbose)
        fprintf(stderr, "frame %4u  hero map (%3d,%2d) scr (%2d,%2d) scroll (%3d,%2d) v=%02x anim=%02x flags=%02x "
                "crouch=%02x ladder=%02x dirs=%x hp=%u atk=%02x/%u%s%s\n",
                g->frame_no, game_hero_map_col(g), game_hero_map_row(g), g->hero_scr_col, g->hero_scr_row,
                g->scroll_col, g->scroll_row, g->vstate, g->hero_anim, g->hero_flags, g->crouching, g->on_ladder,
                g->dirs, g->hp, g->attacking, g->attack_var, g->on_hazard ? " HAZARD" : "",
                g->hero_hit ? " HIT" : "");
    if (a->trace_f) {                                /* inputs move only at the boundaries */
        if (mid_wanted(g) && a->png_every && !a->trace_done) {   /* the half-way picture of a swing (712D) */
            g->mid_pic = 1; fb_fight(a, g); g->mid_pic = 0;
            side_show(a, "w712D", 0);
        }
        if (g->dsv_pic && a->png_every && !a->trace_done) {   /* #118: the death dissolve (99A8), dsv_<next boundary>_<k>.png */
            char path[1100];
            snprintf(path, sizeof path, "%s/dsv_%05u_%03u.png", a->trace_dir, a->trace_n, a->dsv_n++);
            fb_fight(a, g);
            fb_write_png(a, path);
        }
        if (g->walk_in && a->png_every) {            /* #117: the walk-in (7C6E) has no boundary; its pictures go to */
            char path[1100];                         /* walk_<next boundary>_<k>.png, diffed by pixdiff.py */
            snprintf(path, sizeof path, "%s/walk_%05u_%03u.png", a->trace_dir, a->trace_n, a->walk_n++);
            fb_fight(a, g);
            fb_write_png(a, path);
        }
        if (++a->trace_idle > TRACE_IDLE_MAX && !a->quit) {
            fprintf(stderr, "[trace] %u frames without a boundary (a shop or menu waiting on input?): stopping\n", a->trace_idle);
            a->quit = 1; a->trace_done = 1;
        }
        if (a->quit && g->status) g->status->done = 1;
        return;
    }
    if (a->max_frames && g->frame_no >= a->max_frames) a->quit = 1;
    if (a->quit && g->status) g->status->done = 1;   /* let the status screen out */
    if (a->headless) {
        if (g->dsv_pic) return;                         /* a dissolve pass: the script waits */
        if (a->shot_path && g->frame_no == a->shot_frame) dump_png(a, g);
        if (!script_next(a)) {
            if (!a->shot_path || g->frame_no >= a->shot_frame) a->quit = 1;
            g->dirs = 0; set_buttons(g, 0); g->menu_key = 0;
            if (a->quit && g->status) g->status->done = 1;
        }
        else {
            g->dirs = a->script_dirs;
            set_buttons(g, (uint8_t)((a->script_btns & 3) | (a->script_btns & 8 ? 4 : 0)));
            g->menu_key = (uint8_t)(a->script_btns & 4 ? 1 : 0);
        }
        return;
    }
#ifdef HAVE_SDL
    /* #127 smooth scrolling: this step's slide, from where the previous step had everything.
     * Only a plain cavern frame slides; a menu, a cutscene, a dissolve or fast-forward forgets. */
    SmoothOfs so = {0};
    int slide = 0;
    a->sm_live = 0;
    if (a->smooth && !a->turbo && !g->status && !g->tear && !g->dsv_pic && !g->walk_in && !g->encounter_frames &&
        !g->fade_card && !g->dissolve) {
        smooth_town_reset(&a->tsm);
        int pscr = a->sm.scroll_col, prow = a->sm.scroll_row, phave = a->sm.have;
        smooth_step_mode(&a->sm, g, a->smooth);
        smooth_at(&a->sm, 0, &so);
        slide = so.active;
        a->sm_step_no++;
        a->sm_ts0 = vs_slot(a); a->sm_frames = 0; a->sm_f0 = a->fc_no;
        if (a->smlog)
            fprintf(stderr, "SM S %.3f %u have=%d dscr=%d drow=%d dhero=%d,%d ofs=%d,%d,%d,%d active=%d period=%.2f\n", smlog_ms(a), a->sm_step_no,
                    phave, phave ? smooth_wrap_delta(g->scroll_col, pscr, g->map ? g->map->width : 0) : 0,
                    phave ? smooth_wrap_delta(g->scroll_row & 0x3F, prow, 64) : 0,
                    a->sm.start.hx / 8, a->sm.start.hy / 8, a->sm.start.wx, a->sm.start.wy, a->sm.start.hx, a->sm.start.hy, slide,
                    frame_period_ms(a, a->frame_ms));
        a->sm_live = slide;
        a->sm_ofs = so;
        a->sm_last_pc = SDL_GetPerformanceCounter();
        a->sm_gap_ms = (a->disp_ms > 0 ? a->disp_ms : 1000.0 / 60) - 1;   /* #161: the display's own period, not 60 Hz's */
    } else {
        if (a->smlog && a->smooth) fprintf(stderr, "SM R %.3f %u smooth-off-for-this-step status=%d tear=%d\n", smlog_ms(a), a->sm_step_no, g->status != NULL, g->tear != NULL);
        smooth_reset(&a->sm);
    }
    static Uint64 next = 0;
    a->scene = (!g->status && !g->tear && !g->dsv_pic) ? 1 : 0;
    /* #143 split step: a step's first picture goes out in two (scenery, then all of it a refresh later).  With the
     * blade out that is the swing's first picture (712D), which then lasts half the step; its second picture, at the
     * half-way point, changes only the sprites, so it goes out whole. */
    int split_first = split_scene(g);
    if (mid_wanted(g) && !a->turbo && !a->paused && !turbo_skip(a)) {
        /* the first half of the frame: the swing's first step (712D), see mid_wanted */
        Uint64 freq = SDL_GetPerformanceFrequency(), period = (Uint64)(frame_period_ms(a, a->frame_ms) / 1000.0 * (double)freq);
        Uint64 base = frame_clock_base(a, &next), full = base + period, stop = base + period / 2;
        g->mid_pic = 1;
        a->split_now = split_first && split_wanted(a, frame_period_ms(a, a->frame_ms) / 2);
        split_first = 0;
        cavern_draw(a, g, slide ? &so : NULL);
#ifndef __EMSCRIPTEN__
        if (lock_active(a)) lock_arm(a, smooth_lock_frames(frame_period_ms(a, a->frame_ms), fclock_period()) / 2);   /* #161: half the locked step */
#endif
        frame_wait_to(a, g, &full, &stop);
        a->lk_armed = 0;
        g->mid_pic = 0;
        if (slide) so = a->sm_ofs;                       /* the slide goes on from where the first half left it */
    }
    if (!turbo_skip(a)) {
        a->split_now = split_first && split_wanted(a, frame_period_ms(a, a->frame_ms));
        cavern_draw(a, g, slide ? &so : NULL);
        smlog_present(a, 0.0, &so, 1);
        char title[256];
        snprintf(title, sizeof title, "Zeliard - %s  (%d,%d)  LIFE %u/%u  EXP %u  GOLD %u  %s", g->map->name,
                 game_hero_map_col(g), game_hero_map_row(g), g->hp, g->max_hp, g->exp, (unsigned)g->gold, g->message);
        title_paused(a, title);
    }

    /* wait out the frame (4*speed ticks), pumping events */
    a->scene = (!g->status && !g->tear && !g->dsv_pic) ? 1 : 0;
    frame_wait(a, g, &next);
    a->scene = 0;
    if (g->dsv_pic) return;                             /* a dissolve pass reads no keys */
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    audio_hotkeys(a, k);
    /* Paused: hand the engine a frame of nothing rather than the keys the
     * player is using to talk to the pause screen. */
    if (a->paused) { touch_take(&a->touch, NULL); autoatk_reset(&a->atk); g->dirs = 0; g->jump = 0; set_buttons(g, 0); g->menu_key = 0; return; }
    /* #143: the controls as held now OR tapped since the last step, so a tap shorter than the step is not lost */
    TouchSample ts;
    touch_take(&a->touch, &ts);
    uint8_t d = pad_dirs(a);
    d |= key_dirs(a, k, 0);
    d |= ts.dirs;
    g->dirs = d;
    uint8_t b = pad_btns(a);
    int combo = a->sk_combo;
    b |= key_btns(a, k, 0, combo);
    b |= ts.buttons & ~1;                        /* #139: the touch SWORD is the auto-fire (S), as on the shipped apps */
    a->in_town = 0; a->any_press = 0;
    {   /* #154 Modern controls: JUMP (touch, pad A, key D) is the engine's own jump input; off, nothing here changes:
         * the touch JUMP is already Up in ts.dirs, and the pad / key JUMP bindings are not read */
        int jump = ts.jump || (a->modern_ctl && (input_pad_down(&a->in, ACT_JUMP, a->pad) || input_key_down(&a->in, ACT_JUMP, 0, k, combo)));
        g->jump = (uint8_t)ctl_jump(a->modern_ctl, 0, 0, jump, &g->dirs, &b);
        g->modern_jump = (uint8_t)(a->modern_ctl != 0);
    }
    {   /* #158 Modern controls: SWIPE in the air is Down + the sword held (the downward thrust), not the combo pulse */
        int swipe = input_key_down(&a->in, ACT_COMBO, 0, k, combo) || ts.combo || input_pad_down(&a->in, ACT_COMBO, a->pad);
        swipe = swipe_air(a->modern_ctl, hero_airborne(g), swipe, &g->dirs, &b);
        autoatk_step(&a->atk, swipe, input_key_down(&a->in, ACT_AUTOFIRE, 0, k, combo) || ts.sword, &g->dirs, &b);
    }
    set_buttons(g, b);
    g->menu_key = (uint8_t)(key_menu(a, k, 0) || pad_menu(a));   /* FF18 bit0 */
    lat_log("S %u %02x %02x %d 0", g->frame_no, g->dirs, b, a->turbo);   /* #156 test hook: a cavern step */
    /* test hook (#138): ZEL_LIVE_SCRIPT=TOKENS adds --script-style input to a windowed cavern run, one token-frame a
     * step, so a present dump (ZEL_PRESENT_DUMP) can record a repeatable walk at real speed */
    if (a->live_script) {
        if (script_next(a)) {
            g->dirs |= a->script_dirs;
            set_buttons(g, (uint8_t)(b | (a->script_btns & 3) | (a->script_btns & 8 ? 4 : 0)));
        } else if (getenv("ZEL_LIVE_SCRIPT_QUIT")) a->quit = 1;
    }
#endif
}

/* ---------------------------------------------------------------- town */
static void town_present(Town *t)
{
    App *a = app_of(t->user);
    YIELD_TEST(a);
    a->sk_combo = 0;                    /* a stale save/load combo must not suppress input */
    statekeys_osd_tick(&a->sk);
    audio_advance_ms(t->shop ? SPEED_FRAME_MS(SPEED_DEFAULT) : a->frame_ms);   /* a shop's 20 ticks are 84.5 ms at any speed (#133) */
    if (a->speed_req) speed_modal(a, t->g, t);          /* kernel [114] at town.bin 68CD */
    if (a->restore_req) restore_modal(a, t->g, t);          /* kernel [11E] at town.bin 68DC */
    if (a->verbose)
        fprintf(stderr, "town frame %4u  hero map col %3d scr %3d scroll %3d anim %u flags %02x%s%s\n",
                t->frame_no, town_hero_col(t), t->hero_scr_col, t->scroll_col, t->hero_anim, t->hero_flags,
                t->message[0] ? "  msg: " : "", t->message);
    if (a->trace_f) {
        if (t->dsv_pic && a->png_every && !a->trace_done) {   /* #118: [2040]'s passes have no boundary either; the oracle writes */
            char path[1100];                         /* dsv_<next boundary>_<k>.png after each, pixdiff.py diffs them */
            snprintf(path, sizeof path, "%s/dsv_%05u_%03u.png", a->trace_dir, a->trace_n, a->dsv_n++);
            fb_town(a, t);
            fb_write_png(a, path);
        }
        if (++a->trace_idle > TRACE_IDLE_MAX && !a->quit) {
            fprintf(stderr, "[trace] %u frames without a boundary (a shop or menu waiting on input?): stopping\n", a->trace_idle);
            a->quit = 1; a->trace_done = 1;
        }
        if (a->quit) { t->quit = 1; if (t->status) t->status->done = 1; }
        return;
    }
    if (a->max_frames && t->frame_no >= a->max_frames) a->quit = 1;
    if (a->quit && t->status) t->status->done = 1;
    if (a->quit) t->quit = 1;
    if (a->headless) {
        if (t->dsv_pic) return;                         /* a dissolve pass: the script waits */
        if (a->shot_path && t->frame_no == a->shot_frame) {
            fb_town(a, t);
            if (fb_write_png(a, a->shot_path) == 0) fprintf(stderr, "wrote %s (town frame %u, hero col %d)\n", a->shot_path, t->frame_no, town_hero_col(t));
        }
        if (!script_next(a)) {
            if (!a->shot_path || t->frame_no >= a->shot_frame) a->quit = 1;
            t->dirs = 0; t->buttons = 0; t->menu_key = 0;
            if (a->quit) { t->quit = 1; if (t->status) t->status->done = 1; }
        }
        else {
            if ((a->script_btns & 1) && !(t->buttons & 1)) t->btn1_edge = 0xFF;
            if ((a->script_btns & 2) && !(t->buttons & 2)) t->btn2_edge = 0xFF;
            t->dirs = a->script_dirs;
            t->buttons = (uint8_t)((a->script_btns & 3) | (a->script_btns & 8 ? 4 : 0));
            t->menu_key = (uint8_t)(a->script_btns & 4 ? 1 : 0);
            if (a->script_char_new) { t->last_ascii = a->script_char; a->script_char_new = 0; }
        }
        return;
    }
#ifdef HAVE_SDL
    /* #127 smooth scrolling in a town: only the plain street frame slides */
    SmoothOfs so = {0};
    int slide = 0;
    a->sm_live = 0;
    if (a->smooth && !a->turbo && !t->status && !t->shop && !t->dsv_pic && !t->dissolve) {
        smooth_reset(&a->sm);
        smooth_town_step_mode(&a->tsm, t, a->smooth);
        smooth_eval(a->tsm.mode, &a->tsm.start, &a->tsm.end, 0, &so);
        slide = so.active;
        a->sm_step_no++;
        a->sm_ts0 = vs_slot(a); a->sm_frames = 0; a->sm_f0 = a->fc_no;
        if (a->smlog) fprintf(stderr, "SM S %.3f %u town active=%d wx=%d period=%.2f\n", smlog_ms(a), a->sm_step_no, slide, so.wx, frame_period_ms(a, a->frame_ms));
        a->sm_live = slide;
        a->sm_ofs = so;
        a->sm_last_pc = SDL_GetPerformanceCounter();
        a->sm_gap_ms = (a->disp_ms > 0 ? a->disp_ms : 1000.0 / 60) - 1;   /* #161: the display's own period, not 60 Hz's */
    } else smooth_town_reset(&a->tsm);
    /* #133: inside a shop the picture is due at the real time of its tick (the frame wait that used to follow it
     * would add a second 84 ms, and one that depends on the speed); shop_pace waits for it first */
    const int shop_rt = t->shop && !t->status && !t->dsv_pic && !t->dissolve;
    if (shop_rt) { a->scene = 0; shop_pace(a, t, t->shop->tick_n); }
    if (!turbo_skip(a)) {
        a->split_now = !shop_rt && !t->status && !t->shop && !t->dsv_pic && !t->dissolve && split_wanted(a, frame_period_ms(a, a->frame_ms));   /* #143 */
        a->fast_pic = shop_rt && fast_phase(a, t) == 1;   /* #155: the printer's boundary picture waits for a refresh too */
        town_draw(a, t, slide ? &so : NULL);
        a->fast_pic = 0;
        smlog_present(a, 0.0, &so, 1);
        char title[768];
        snprintf(title, sizeof title, "Zeliard - %s  col %d  LIFE %u/%u  GOLD %u  %.400s", t->map->label,
                 town_hero_col(t), t->g->hp, t->g->max_hp, (unsigned)t->g->gold, t->message);
        title_paused(a, title);
    }
    static Uint64 next = 0;
    a->scene = (!t->shop && !t->status && !t->dsv_pic) ? 2 : 0;
    if (shop_rt) { Uint64 nx = SDL_GetPerformanceCounter(); frame_wait_to(a, t->g, &nx, &nx); }   /* events only: the wait was shop_pace */
    else if (t->dsv_pic && a->fast_talk)     /* #148: a dissolve pass ([2040], town or shop) FAST_TALK_MULT times as fast */
        frame_wait_period(a, t->g, &next, frame_period_ms(a, a->frame_ms) / FAST_TALK_MULT);
    else frame_wait(a, t->g, &next);         /* the Game, so the save/load keys work in a town too */
    a->scene = 0;
    if (t->dsv_pic) return;                             /* a dissolve pass reads no keys */
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    audio_hotkeys(a, k);
    if (a->paused) { touch_take(&a->touch, NULL); autoatk_reset(&a->atk); t->dirs = 0; t->buttons = 0; t->menu_key = 0; return; }
    TouchSample ts;                          /* #143: held now OR tapped since the last step, as in the cavern */
    touch_take(&a->touch, &ts);
    uint8_t d = pad_dirs(a);
    d |= key_dirs(a, k, 1);
    d |= ts.dirs;
    t->dirs = d;
    uint8_t b = pad_btns(a);
    int combo = a->sk_combo;
    b |= key_btns(a, k, 1, combo);
    b |= ts.buttons;
    a->in_town = 1; a->any_press = 0;
    {   /* #154 Modern controls: a town has no jump; JUMP is OK (talk, pick), as A is on a pad (autoatk.h ctl_jump) */
        int jump = ts.jump || (a->modern_ctl && (input_pad_down(&a->in, ACT_JUMP, a->pad) || input_key_down(&a->in, ACT_JUMP, 1, k, combo)));
        uint8_t td = (uint8_t)d;
        ctl_jump(a->modern_ctl, 1, shop_text_entry, jump, &td, &b);
        t->dirs = td; d = td;
    }
    {   /* the A / S keys are cavern-only (Up is a door here); the touch Combo keeps its old town behaviour */
        uint8_t td = d;
        autoatk_step(&a->atk, ts.combo, 0, &td, &b);
        t->dirs = td;
    }
    if (a->live_script) {               /* ZEL_LIVE_SCRIPT (test hook, #138), as in the cavern */
        if (script_next(a)) { t->dirs |= a->script_dirs; b |= (uint8_t)(a->script_btns & 3); }
        else if (getenv("ZEL_LIVE_SCRIPT_QUIT")) a->quit = 1;
    }
    lat_log("S %u %02x %02x %d %d", t->frame_no, t->dirs, b, a->turbo, t->shop != NULL);   /* #156 test hook: a town step (1: in a shop) */
    int menu = key_menu(a, k, 1) || pad_menu(a);
    /* #152 Modern UI, the sage's "Input name:" (kenjpro A559): pad A is Enter (save) rather than ACT_UP's jump,
     * B is the magic (back); an empty box gets the next free HERO1..9 typed into it; NEW / LB type one any time.
     * The bytes go to FF29 one a poll, as typed keys do; outside the box the queue is dropped. */
    if (!shop_text_entry) a->name_qn = 0;
    else if (a->modern_ui) {
        if (!a->sage_was && !t->g->player_name[0]) sage_new_name(a);
        if (a->pad && SDL_GameControllerGetButton(a->pad, SDL_CONTROLLER_BUTTON_A)) {
            menu = 1;
            if (!SDL_GameControllerGetButton(a->pad, SDL_CONTROLLER_BUTTON_DPAD_UP) && !(pad_stick_dirs(a) & DIR_UP) &&
                !(key_dirs(a, k, 1) & DIR_UP) && !(ts.dirs & DIR_UP))
                t->dirs &= (uint8_t)~DIR_UP;
        }
        if (a->pad && SDL_GameControllerGetButton(a->pad, SDL_CONTROLLER_BUTTON_B)) b |= 2;
        if (a->name_qn && !t->last_ascii) {
            t->last_ascii = a->name_q[0];
            memmove(a->name_q, a->name_q + 1, (size_t)--a->name_qn);
        }
    }
    a->sage_was = shop_text_entry;
    if ((b & 1) && !(t->buttons & 1)) t->btn1_edge = 0xFF;
    if ((b & 2) && !(t->buttons & 2)) t->btn2_edge = 0xFF;
    t->buttons = b;
    t->menu_key = (uint8_t)menu;   /* FF18 bit0 */
#endif
}

/* ------------------------------------------------------------- the config */
/* #42: the settings file.  SDL_GetPrefPath is the player's data directory
 * ("awkto"/"zeliard"), and its own fallback is a dotfile (config_default_path).
 * Both are pure path computations; no SDL subsystem needs to be up. */
static void config_resolve_path(char *out, size_t n, const char *argv0)
{
#ifdef HAVE_SDL
    char *pref = SDL_GetPrefPath("awkto", "zeliard");
    if (pref) { snprintf(out, n, "%szeliard.ini", pref); SDL_free(pref); return; }
#endif
    config_default_path(out, n, argv0);
}

/* Fold what the run actually used back into the config, so the in-game
 * toggles (F3 filter, F11 fullscreen, F1/F2 audio) survive the exit.  The game
 * folder is only remembered when it was named (--dir) or already known, not
 * when one of the built-in probes happened to find a relative one. */
static void config_capture(Config *c, const App *a, const char *dir, int backend,
                           int remember_dir)
{
    if (remember_dir && dir) snprintf(c->dir, sizeof c->dir, "%s", dir);
    c->scale = a->scale;
    c->fullscreen = a->fullscreen;
    c->zoom = a->zoom;                  /* the level: 0 off / normal, 1 cropped, 2 and 3 the zoom-out levels */
    c->smooth = a->smooth;
    c->wide = a->wide;
    c->split_step = a->split;
    c->smooth_lock = a->smooth_lock;    /* #161 */
    c->fix_feather = a->fix_feather;
    c->fast_talk = a->fast_talk;
    c->modern_ui = a->modern_ui;        /* #152 */
    c->modern_controls = a->modern_ctl; /* #154 */
    c->legend_hide = a->legend_hide;    /* #149 */
    c->speed = a->speed;                /* #145: F9, the menu's Speed row and the touch strip's - / + */
    snprintf(c->video, sizeof c->video, "%s", video_mode_name(a->video_next >= 0 ? a->video_next : a->video));   /* #139: a menu pick is for the next start */
    snprintf(c->filter, sizeof c->filter, "%s", present_filter_name(a->filter));
    snprintf(c->aspect, sizeof c->aspect, "%s", a->square ? "1:1" : "4:3");
    c->music = music_on; c->sfx = sfx_on;
    c->speaker = backend == AUDIO_SPEAKER ? 1 : 0;
    if (a->audio_next >= 0) { backend = a->audio_next; c->speaker = backend == AUDIO_SPEAKER ? 1 : 0; }
    snprintf(c->audio, sizeof c->audio, "%s", audio_backend_key(backend));
#ifdef HAVE_SDL
    if (a->touch_cfg) {                 /* #139: the menu's Controls rows changed them */
        snprintf(c->touch, sizeof c->touch, "%s", touch_mode_name(a->touch.mode));
        c->touch_size = a->touch.size;
        c->touch_opacity = a->touch.opacity;
        c->touch_height = a->touch.height;               /* #157 */
        c->touch_pills = a->touch.pills;                 /* #160 */
        c->touch_haptics = a->haptics;
        c->touch_speed_strip = a->touch.speed_strip;   /* #154 */
        snprintf(c->orientation, sizeof c->orientation, "%s", a->landscape ? "landscape" : "portrait");
    }
#endif
}

#ifdef __EMSCRIPTEN__
static void prefs_save(const App *a)
{
    if (!g_prefs_cfg || a->headless) return;
    config_capture(g_prefs_cfg, a, NULL, g_prefs_backend, 0);
    config_save(g_prefs_cfg);
}
#endif

/* #42 first run: the game files are copyrighted and stay user-supplied, so say
 * so and say where.  SDL builds get a real dialog; headless stays on stderr. */
static void no_game_files(const char *cfgpath, const char *datadir, int headless)
{
    char msg[2048];
    snprintf(msg, sizeof msg,
        "Zeliard's game data files were not found.\n\n"
        "They are copyrighted and are not included with this port.  Put the\n"
        "original files (ZELRES1.SAR, ZELRES2.SAR, ZELRES3.SAR, GAME.BIN, ...)\n"
        "in one of these folders:\n"
        "    zeliard/    ../zeliard/    ./\n"
        "or, for an installed copy, the per-user folder\n    %s\n"
        "or start it with  --dir /path/to/the/files\n\n"
        "The folder that works is remembered in:\n    %s", datadir[0] ? datadir : "(SDL_GetPrefPath)/game", cfgpath);
#ifdef __ANDROID__
    snprintf(msg, sizeof msg,
        "Zeliard's game data files were not found.\n\n"
        "They are copyrighted and are not included with this app.  Copy the\n"
        "original files (ZELRES1.SAR, ZELRES2.SAR, ZELRES3.SAR, GAME.BIN, ...)\n"
        "into this folder on the phone (a file manager or 'adb push'):\n\n    %s\n\n"
        "or long-press the app icon and choose \"Choose game files\" to pick\n"
        "the folder or a .zip.  Then start the app again.", datadir[0] ? datadir : "Android/data/com.awkto.zeliard.port/files/game");
#endif
    fprintf(stderr, "%s\n", msg);
#ifdef HAVE_SDL
    if (!headless && SDL_Init(SDL_INIT_VIDEO) == 0) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Zeliard - game files not found", msg, NULL);
        SDL_Quit();
    }
#else
    (void)headless;
#endif
}

int main(int argc, char **argv)
{
    static App a; memset(&a, 0, sizeof a);
    a.frame_ms = FRAME_MS_DEFAULT; a.speed = SPEED_DEFAULT; a.scale = 3; a.video = VID_MCGA; a.ring_dbg = -1;
    a.video_next = a.audio_next = -1;
    a.legend_hide = 1;                          /* #149: the legend keeps what is not reached yet hidden */
    a.last_dev = -1;                            /* #152: no device used yet */
#ifdef __ANDROID__
    a.modern_ui = 1;                            /* #152: a phone has no keyboard */
    a.modern_ctl = 1;                           /* #154: a JUMP button and the Xbox-style layout on a phone */
    a.menu_layout = MENU_LAYOUT_MOBILE;         /* #139: touch first on a phone */
#else
    a.menu_layout = MENU_LAYOUT_DESKTOP;
#endif
    a.filter = FILTER_SHARP;                    /* #53: the fidelity-first default */
    Config cfg; char cfgpath[CONFIG_PATH_MAX];
    config_resolve_path(cfgpath, sizeof cfgpath, argv[0]);
    config_load(&cfg, cfgpath);                 /* #42: absent = all defaults */
#ifdef HAVE_SDL
    input_init(&a.in, &cfg);                    /* #42 step 2: key.* / pad.* over the defaults */
#endif
    Shell *sh = &a.sh;
    const char *dir = NULL;
    int map_idx = 0, pos_col = -1, pos_row = -1, start_in_town = -1, town_col = -1, town_scr = -1, town_anim = -1, town_face = 0, npc_i = -1, npc_f = 0;
    int touch_mode = -1;                        /* #54: --touch auto|on|off (auto = first touch shows it); -1 = not given */
    int dbg_sword = -1, dbg_shield = -1, dbg_level = -1, dbg_life = -1;
    long dbg_exp = -1, dbg_gold = -1, dbg_keys = -1, dbg_bank = -1, dbg_worn = -1;
    const char *dbg_potions = NULL, *dbg_spells = NULL, *cave_poke = NULL;
    int dbg_sages = -1;
    int dbg_magic_sel = 0, dbg_magic_n = 0;
    const char *save_name = "ZELIARD", *load_name = NULL, *save_now = NULL;
    const char *sync_action = NULL, *sync_key_opt = NULL, *sync_base_opt = NULL;   /* #55 */
    int sync_force = 0;
    const char *pilot_route = NULL, *emit_path = NULL;
    int nflags = 0; uint8_t flag_at[0x4A], flag_val[0x4A];
    a.pilot_tail = 10;
    /* the intro runs on a plain interactive launch, the way GAME.BIN runs
     * opdemo when it was given no command-line argument; anything that names a
     * start state or a scripted/headless run suppresses it. */
    int explicit_start = 0;
    a.intro = -1;
    const char *wav_path = NULL;
    const char *gd_art_name = NULL, *gd_art_path = NULL;
    int want_audio = 1, audio_backend = AUDIO_ADLIB, music_force = -2;
    /* #42: which settings the command line named, so the config can fill in
     * only the rest (a flag always wins). */
    int have_scale = 0, have_fullscreen = 0, have_zoom = 0, have_smooth = 0, have_wide = 0, have_video = 0, have_filter = 0,
        have_aspect = 0, have_music = 0, have_speaker = 0, have_split = 0, have_lock = 0, have_fix_feather = 0, have_fast_talk = 0,
        have_speed = 0, have_modern = 0, have_mctl = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--dir") && i + 1 < argc) dir = argv[++i];
        else if (!strcmp(argv[i], "--map") && i + 1 < argc) { map_idx = (int)strtol(argv[++i], NULL, 0); explicit_start = 1; }
        else if (!strcmp(argv[i], "--pos") && i + 2 < argc) { pos_col = atoi(argv[++i]); pos_row = atoi(argv[++i]); explicit_start = 1; }
        else if (!strcmp(argv[i], "--headless")) { a.headless = 1; explicit_start = 1; }
        else if (!strcmp(argv[i], "--screenshot") && i + 2 < argc) { a.shot_frame = (unsigned)atoi(argv[++i]); a.shot_path = argv[++i]; a.headless = 1; explicit_start = 1; }
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) { a.script = argv[++i]; explicit_start = 1; }
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) { a.scale = atoi(argv[++i]); have_scale = 1; }
        /* the scaling filter (F3 cycles it); default sharp-bilinear */
        else if (!strcmp(argv[i], "--filter") && i + 1 < argc) {
            a.filter = present_filter_by_name(argv[++i]);
            if (a.filter < 0) { fprintf(stderr, "--filter: expected integer, sharp, smooth, scanlines, soft-scanlines, crt or crt-curved\n"); return 2; }
            have_filter = 1;
        }
        else if (!strcmp(argv[i], "--touch") && i + 1 < argc) {
            touch_mode = touch_mode_by_name(argv[++i]);
            if (touch_mode < 0) { fprintf(stderr, "--touch: expected on, off or auto\n"); return 2; }
        }
        else if (!strcmp(argv[i], "--menu-layout") && i + 1 < argc) {      /* #139: which in-game menu look (testing the phone one on a desktop) */
            a.menu_layout = menu_layout_by_name(argv[++i]);
            if (a.menu_layout < 0) { fprintf(stderr, "--menu-layout: expected desktop or mobile\n"); return 2; }
        }
        else if (!strcmp(argv[i], "--fullscreen")) { a.fullscreen = 1; have_fullscreen = 1; }
        else if (!strcmp(argv[i], "--zoom")) { a.zoom = ZOOM_CROP; have_zoom = 1; }       /* start zoomed (Z toggles) */
        else if (!strncmp(argv[i], "--zoom=", 7) && argv[i][7] >= '0' && argv[i][7] <= '3' && !argv[i][8]) { a.zoom = argv[i][7] - '0'; have_zoom = 1; }   /* start at a zoom level (0..3, render.h) */
        else if (!strcmp(argv[i], "--smooth")) { a.smooth = SMOOTH_CAMERA; have_smooth = 1; } /* smooth scrolling (T cycles the modes, #127, #138) */
        else if (!strncmp(argv[i], "--smooth=", 9)) {
            char *e; long v = strtol(argv[i] + 9, &e, 10);
            if (e == argv[i] + 9 || *e || v < 0 || v >= SMOOTH_MODES) { fprintf(stderr, "--smooth=N: expected 0 (off), 1 (camera), 2 (full), 3 (soft) or 4 (hybrid)\n"); return 2; }
            a.smooth = (int)v; have_smooth = 1;
        }
        else if (!strcmp(argv[i], "--smooth-log")) { a.smlog = 1;
#ifdef __EMSCRIPTEN__
            smooth_vs_init();
#endif
        }                    /* test only: log every smooth present to stderr (#131) */
        else if (!strcmp(argv[i], "--split-step")) { a.split = 1; have_split = 1; }   /* #143: a step in two pictures, scenery first */
        else if (!strcmp(argv[i], "--fix-feather")) { a.fix_feather = 1; have_fix_feather = 1; }   /* #150: the Kioku Feather goes to the last sage */
        else if (!strcmp(argv[i], "--fast-talk")) { a.fast_talk = 1; have_fast_talk = 1; }       /* #148: shop text at once, waits faster */
        else if (!strcmp(argv[i], "--modern-ui")) { a.modern_ui = 1; have_modern = 1; }   /* #152 */
        else if (!strcmp(argv[i], "--no-modern-ui")) { a.modern_ui = 0; have_modern = 1; }
        else if (!strcmp(argv[i], "--modern-controls")) { a.modern_ctl = 1; have_mctl = 1; }   /* #154 */
        else if (!strcmp(argv[i], "--no-modern-controls")) { a.modern_ctl = 0; have_mctl = 1; }
        else if (!strncmp(argv[i], "--modern-controls=", 18) && (argv[i][18] == '0' || argv[i][18] == '1') && !argv[i][19]) { a.modern_ctl = argv[i][18] - '0'; have_mctl = 1; }
        else if (!strncmp(argv[i], "--modern-ui=", 12) && (argv[i][12] == '0' || argv[i][12] == '1') && !argv[i][13]) { a.modern_ui = argv[i][12] - '0'; have_modern = 1; }
        else if (!strcmp(argv[i], "--no-split-step")) { a.split = 0; have_split = 1; }   /* #145: it is on by default */
        else if (!strncmp(argv[i], "--split-step=", 13) && argv[i][13] >= '0' && argv[i][13] <= '2' && !argv[i][14]) { a.split = argv[i][13] - '0'; have_split = 1; }
        else if (!strcmp(argv[i], "--split-step=sprites")) { a.split = SPLIT_SPRITES; have_split = 1; }
        else if (!strcmp(argv[i], "--split-step=wipe")) { a.split = SPLIT_WIPE; have_split = 1; }   /* #161 */
        else if (!strcmp(argv[i], "--smooth-lock")) { a.smooth_lock = 1; have_lock = 1; }           /* #161 */
        else if (!strcmp(argv[i], "--no-smooth-lock")) { a.smooth_lock = 0; have_lock = 1; }
        else if (!strcmp(argv[i], "--wide")) { a.wide = 1; have_wide = 1; }       /* the 16:10 cavern view (W toggles, #126) */
        /* the drivers all drew for a 4:3 monitor, so their pixels are not
         * square; --aspect 1:1 turns the correction off for pixel-peeping
         * against docs/screenshots/, which are native framebuffer grabs */
        else if (!strcmp(argv[i], "--aspect") && i + 1 < argc) {
            const char *v = argv[++i];
            if (!strcmp(v, "1:1") || !strcmp(v, "square")) a.square = 1;
            else if (!strcmp(v, "4:3") || !strcmp(v, "crt")) a.square = 0;
            else { fprintf(stderr, "--aspect: expected 4:3 or 1:1\n"); return 1; }
            have_aspect = 1;
        }
        else if (!strcmp(argv[i], "--video") && i + 1 < argc) {
            a.video = video_mode_by_name(argv[++i]);
            if (a.video < 0) { fprintf(stderr, "unknown --video %s (mcga cga cga2 ega hgc tandy)\n", argv[i]); return 2; }
            have_video = 1;
        }
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) { a.max_frames = (unsigned)atoi(argv[++i]); explicit_start = 1; }
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc) { int v = atoi(argv[++i]); a.speed = v < 1 ? 1 : v > 10 ? 10 : v; a.frame_ms = SPEED_FRAME_MS(a.speed); have_speed = 1; }
        else if (!strcmp(argv[i], "--town") && i + 1 < argc) { start_in_town = (int)strtol(argv[++i], NULL, 0); explicit_start = 1; }
        else if (!strcmp(argv[i], "--town-col") && i + 1 < argc) town_col = (int)strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--town-scr") && i + 1 < argc) town_scr = (int)strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--town-npc") && i + 2 < argc) { npc_i = atoi(argv[++i]); npc_f = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--town-anim") && i + 2 < argc) { town_anim = atoi(argv[++i]); town_face = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--sound")) sound_set_log(1);
        else if (!strcmp(argv[i], "--no-music")) { want_audio = 0; have_music = 1; }
        else if (!strcmp(argv[i], "--speaker")) { audio_backend = AUDIO_SPEAKER; have_speaker = 1; }
        else if (!strcmp(argv[i], "--tandy")) { audio_backend = AUDIO_TANDY; have_speaker = 1; }
        else if (!strcmp(argv[i], "--audio") && i + 1 < argc) {
            int b = audio_backend_by_name(argv[++i]);
            if (b < 0) { fprintf(stderr, "unknown --audio %s (adlib speaker tandy)\n", argv[i]); return 2; }
            audio_backend = b; have_speaker = 1;
        }
        else if (!strcmp(argv[i], "--dump-audio") && i + 1 < argc) wav_path = argv[++i];
        else if (!strcmp(argv[i], "--music") && i + 1 < argc) music_force = (int)strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--sword") && i + 1 < argc) dbg_sword = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shield") && i + 1 < argc) dbg_shield = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--level") && i + 1 < argc) dbg_level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--life") && i + 1 < argc) dbg_life = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--exp") && i + 1 < argc) dbg_exp = atol(argv[++i]);
        else if (!strcmp(argv[i], "--gold") && i + 1 < argc) dbg_gold = atol(argv[++i]);
        else if (!strcmp(argv[i], "--bank") && i + 1 < argc) dbg_bank = atol(argv[++i]);
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) dbg_keys = atol(argv[++i]);
        else if (!strcmp(argv[i], "--worn") && i + 1 < argc) dbg_worn = atol(argv[++i]);
        else if (!strcmp(argv[i], "--potions") && i + 1 < argc) dbg_potions = argv[++i];
        else if (!strcmp(argv[i], "--spells") && i + 1 < argc) dbg_spells = argv[++i];
        else if (!strcmp(argv[i], "--sages") && i + 1 < argc) {        /* [E5], hex (#150) */
            char *e; const char *v = argv[++i]; long n = strtol(v, &e, 16);
            if (*e || e == v || n < 0 || n > 0xFF) { fprintf(stderr, "--sages %s: want a hex byte\n", v); return 2; }
            dbg_sages = (int)n;
        }
        else if (!strcmp(argv[i], "--cave") && i + 1 < argc) cave_poke = argv[++i];
        else if (!strcmp(argv[i], "--magic") && i + 1 < argc) {     /* SEL=COUNT: select spell SEL, COUNT charges */
            const char *v = argv[++i];
            dbg_magic_sel = atoi(v); const char *e = strchr(v, '='); dbg_magic_n = e ? atoi(e + 1) : 9;
            if (dbg_magic_sel < 1 || dbg_magic_sel > 7) { fprintf(stderr, "--magic: want SEL[=COUNT], SEL 1..7\n"); return 2; }
        }
        else if (!strcmp(argv[i], "--name") && i + 1 < argc) save_name = argv[++i];
        else if (!strcmp(argv[i], "--load") && i + 1 < argc) { load_name = argv[++i]; explicit_start = 1; }
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) { save_now = argv[++i]; explicit_start = 1; }
        else if (!strcmp(argv[i], "--sync") && i + 1 < argc) sync_action = argv[++i];
        else if (!strcmp(argv[i], "--sync-key") && i + 1 < argc) sync_key_opt = argv[++i];
        else if (!strcmp(argv[i], "--sync-base") && i + 1 < argc) sync_base_opt = argv[++i];
        else if (!strcmp(argv[i], "--force")) sync_force = 1;
        else if (!strcmp(argv[i], "--gd-art") && i + 2 < argc) { gd_art_name = argv[++i]; gd_art_path = argv[++i]; }
        else if (!strcmp(argv[i], "--intro")) a.intro = 1;
        else if (!strcmp(argv[i], "--no-intro")) a.intro = 0;
        else if (!strcmp(argv[i], "--intro-act") && i + 1 < argc) { a.intro_act = atoi(argv[++i]); a.intro = 1; a.intro_only = 1; }
        else if (!strcmp(argv[i], "--ending")) { a.ending = 1; a.intro = 1; a.intro_only = 1; }
        else if (!strcmp(argv[i], "--cutscene-frames") && i + 1 < argc) a.cs_frames = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--yield-test")) a.yield_test = 1;
        else if (!strcmp(argv[i], "--verbose") || !strcmp(argv[i], "-v")) a.verbose = 1;
        else if (!strcmp(argv[i], "--trace") && i + 1 < argc) { a.trace_dir = argv[++i]; a.headless = 1; explicit_start = 1; }
        else if (!strcmp(argv[i], "--state-save-at") && i + 2 < argc) { a.state_save_at = (unsigned)atoi(argv[++i]); a.state_save = argv[++i]; explicit_start = 1; }
        else if (!strcmp(argv[i], "--state-load") && i + 1 < argc) { a.state_load = argv[++i]; explicit_start = 1; }
        else if (!strcmp(argv[i], "--state-dir") && i + 1 < argc) a.state_dir_opt = argv[++i];
        else if (!strcmp(argv[i], "--state-inject") && i + 1 < argc) {
            /* #52 step 2: queue a save/load at trace boundary N, the headless
             * equivalent of pressing the key.  save:N[:slot] / load:N[:slot]. */
            char spec[64]; snprintf(spec, sizeof spec, "%s", argv[++i]);
            char *p = spec, *e = NULL;
            int kind = 0, slot = -1;
            if (!strncmp(p, "save:", 5)) { kind = STATE_REQ_SAVE; p += 5; }
            else if (!strncmp(p, "load:", 5)) { kind = STATE_REQ_LOAD; p += 5; }
            unsigned frame = (unsigned)strtoul(p, &e, 10);
            if (e && *e == ':') slot = (int)strtol(e + 1, NULL, 10);
            if (!kind || !e || e == p || a.n_st_ev >= 8) {
                fprintf(stderr, "--state-inject %s: want save:N[:slot] or load:N[:slot]\n", spec);
                return 2;
            }
            a.st_ev[a.n_st_ev].kind = kind; a.st_ev[a.n_st_ev].frame = frame;
            a.st_ev[a.n_st_ev].slot = slot; a.n_st_ev++;
        }
        else if (!strcmp(argv[i], "--png-every") && i + 1 < argc) a.png_every = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--trace-fields")) { trace_list_fields(stdout); return 0; }
        else if (!strcmp(argv[i], "--flag") && i + 1 < argc) {
            /* the story-flag array BASE:0000-0049 ([49] = Jashiin's end-game flag), e.g.
             * `--flag 12=08`: bsmp's sentry steps aside for the Hero's Crest */
            char *e; const char *v = argv[++i];
            long n = strtol(v, &e, 16), val = 0xFF;
            if (*e == '=') { const char *w = e + 1; val = strtol(w, &e, 16); if (e == w) n = -1; }
            if (*e || e == v || n < 0 || n > 0x49 || val < 0 || val > 0xFF || nflags >= 0x4A) {
                fprintf(stderr, "--flag %s: want N[=V], hex, N 0..49, V 0..FF\n", v); return 2;
            }
            flag_at[nflags] = (uint8_t)n; flag_val[nflags++] = (uint8_t)val;
        }
        else if (!strcmp(argv[i], "--pilot") && i + 1 < argc) { pilot_route = argv[++i]; explicit_start = 1; }
        else if (!strcmp(argv[i], "--pilot-tail") && i + 1 < argc) a.pilot_tail = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--emit-script") && i + 1 < argc) emit_path = argv[++i];
        else { usage(); return 2; }
    }
#ifdef HAVE_SDL
    if (!a.headless && !a.script && getenv("ZEL_LIVE_SCRIPT") && *getenv("ZEL_LIVE_SCRIPT")) { a.script = getenv("ZEL_LIVE_SCRIPT"); a.live_script = 1; }
    if (!a.headless && getenv("ZEL_LAT_LOG") && *getenv("ZEL_LAT_LOG")) { lat_f = fopen(getenv("ZEL_LAT_LOG"), "w"); if (lat_f) setvbuf(lat_f, NULL, _IOLBF, 0); }   /* #156 test hook */
#endif
    /* #42: the config fills in whatever the command line did not name.  It is a
     * player's window/audio preference, so a headless run (--screenshot,
     * --script, --trace: the harness) ignores it -- there only the game folder
     * is taken from it, keeping `make verify` independent of the developer's
     * saved settings. */
    if (!a.headless) {
        if (!have_scale && cfg.scale > 0) a.scale = cfg.scale;
        if (!have_fullscreen && cfg.fullscreen >= 0) a.fullscreen = cfg.fullscreen;
        if (!have_zoom && cfg.zoom >= 0) a.zoom = cfg.zoom;
        if (!have_smooth && cfg.smooth >= 0) a.smooth = cfg.smooth < SMOOTH_MODES ? cfg.smooth : SMOOTH_CAMERA;
        if (!have_wide && cfg.wide >= 0) a.wide = cfg.wide;
        if (!have_lock && cfg.smooth_lock >= 0) a.smooth_lock = cfg.smooth_lock;   /* #161 */
        if (!have_fix_feather && cfg.fix_feather >= 0) a.fix_feather = cfg.fix_feather;
        if (!have_fast_talk && cfg.fast_talk >= 0) a.fast_talk = cfg.fast_talk;
#ifndef __EMSCRIPTEN__
        if (!have_split) a.split = cfg.split_step >= 0 ? cfg.split_step : 1;   /* #145: on unless switched off */
#else
        if (!have_split && cfg.split_step >= 0) a.split = cfg.split_step;     /* the web build: off unless asked (no per-refresh present yet) */
#endif
        if (!have_modern && cfg.modern_ui >= 0) a.modern_ui = cfg.modern_ui;   /* #152 */
        if (!have_mctl && cfg.modern_controls >= 0) a.modern_ctl = cfg.modern_controls;   /* #154 */
        if (cfg.legend_hide >= 0) a.legend_hide = cfg.legend_hide;            /* #149 */
        if (!have_speed) {                      /* #145: the player's speed, else digit 6; the engine's own default stays 5 */
            a.speed = cfg.speed >= 1 && cfg.speed <= 10 ? cfg.speed : SPEED_PLAYER_DEFAULT;
            a.frame_ms = SPEED_FRAME_MS(a.speed);
        }
        if (!have_video && cfg.video[0])   { int m = video_mode_by_name(cfg.video); if (m >= 0) a.video = m; }
        if (!have_filter && cfg.filter[0]) { int f = present_filter_by_name(cfg.filter); if (f >= 0) a.filter = f; }
        if (!have_aspect && cfg.aspect[0]) a.square = !strcmp(cfg.aspect, "1:1") || !strcmp(cfg.aspect, "square");
        if (!have_music && cfg.music >= 0) music_on = cfg.music;
        if (cfg.sfx >= 0) sfx_on = cfg.sfx;
        if (!have_speaker && cfg.speaker >= 0) audio_backend = cfg.speaker ? AUDIO_SPEAKER : AUDIO_ADLIB;
        if (!have_speaker && cfg.audio[0]) { int b = audio_backend_by_name(cfg.audio); if (b >= 0) audio_backend = b; }
    }
    /* #126: the wide view is a player-facing presentation of the live game.  The engine's own paths (the trace,
     * the scenarios, --screenshot, any headless run) never draw it, so make verify and the oracle comparisons
     * cannot see it. */
    if (a.wide && a.headless) {
        if (a.trace_dir) { fprintf(stderr, "--wide cannot be combined with --trace\n"); return 2; }
        fprintf(stderr, "[video] --wide ignored: headless runs draw the original frame\n");
        a.wide = 0;
    }
    if (touch_mode < 0) touch_mode = (!a.headless && cfg.touch[0]) ? touch_mode_by_name(cfg.touch) : 0;   /* #139: remembered by the menu */
    if (touch_mode < 0) touch_mode = 0;
#ifdef HAVE_SDL
    touch_init(&a.touch, touch_mode, a.headless ? -1 : cfg.touch_size, a.headless ? -1 : cfg.touch_opacity);
    /* #154: the pad's Xbox-style defaults and the touch look.  The engine's Game.modern_jump is only ever set by the
     * live input path (present / town_present), never headless: --trace, --script and the scenarios read the original */
    input_set_modern(&a.in, a.modern_ctl);
    touch_set_controls(&a.touch, a.modern_ctl);
    touch_set_speed_strip(&a.touch, !a.headless && cfg.touch_speed_strip == 1);
    if (!a.headless && cfg.touch_height >= 0) touch_set_height(&a.touch, cfg.touch_height);   /* #157: Middle unless set */
    if (!a.headless && cfg.touch_pills >= 0) touch_set_pills(&a.touch, cfg.touch_pills);      /* #160: Top unless set */
#endif
    a.haptics = cfg.touch_haptics != 0;                   /* #139: on unless switched off */
    a.landscape = !strcmp(cfg.orientation, "landscape");
    video_set_current(a.video);
    if (a.intro < 0) a.intro = !explicit_start;
    /* GAME.BIN comes back from the demo and starts a new game in the castle */
    if (a.intro && !a.intro_only && !explicit_start && start_in_town < 0) start_in_town = 0;
    /* #42: resolve the game folder once, so a first run can say what is missing
     * before anything tries to open it.  Order: --dir, the config's remembered
     * folder, then zeliard/ ../zeliard/ ./. */
    shell_set_config_dir(cfg.dir);
#ifdef __EMSCRIPTEN__
    g_prefs_cfg = &cfg; g_prefs_backend = audio_backend;
#endif
    char datadir[CONFIG_PATH_MAX]; datadir[0] = 0;
#ifdef HAVE_SDL
    /* #56: an installed copy (.deb/AppImage) has no useful working directory,
     * so also look in <pref path>/game (~/.local/share/awkto/zeliard/game) */
    if (!a.headless) {
#ifdef __ANDROID__
        /* app-specific external storage: reachable from a file manager / adb
         * push without any storage permission (Android/data/<pkg>/files/game) */
        const char *ext = SDL_AndroidGetExternalStoragePath();
        if (ext) {
            snprintf(datadir, sizeof datadir, "%s/game", ext);
            MKDIR(datadir);
            shell_set_data_dir(datadir);
        }
#else
        char *p = SDL_GetPrefPath("awkto", "zeliard");
        if (p) { snprintf(datadir, sizeof datadir, "%sgame", p); SDL_free(p); shell_set_data_dir(datadir); }
#endif
    }
#endif
    const char *gdir = shell_find_dir(dir);
    if (!gdir) { no_game_files(cfgpath, datadir, a.headless); return 1; }
    /* --sync is a tool run (#55): it reads/writes the .usr files and the sync
     * link record, never the player's config, and exits before any engine start. */
    if (sync_action) return sync_cli(&cfg, cfgpath, gdir, sync_action, sync_force, sync_key_opt, sync_base_opt);
    if (sync_force || sync_key_opt || sync_base_opt) { fprintf(stderr, "--force/--sync-key/--sync-base need --sync status|pull|push\n"); return 2; }
    /* --gd-art NAME OUT.png: render one intro/ending resource the way
     * tools/grp2png.py's render_gd does, so the two decoders can be diffed
     * (port/tools/compare_gdart.py, `make verify`). */
    if (gd_art_name) {
        const GdArt *art = gd_art_find(gd_art_name);
        if (!art) { fprintf(stderr, "unknown gd resource %s\n", gd_art_name); return 2; }
        size_t rlen = 0;
        uint8_t *raw = sar_load(gdir, art->archive, art->res - 1, 1, &rlen);
        if (!raw) { fprintf(stderr, "cannot load %s\n", art->name); return 1; }
        static uint8_t buf[0x30000];
        size_t n;
        if (art->unp == 1)      n = gd_unpack_rle(raw, rlen, buf, sizeof buf);
        else if (art->unp == 2) n = gd_unpack_mask(raw, rlen, buf, sizeof buf, 0);
        else if (art->unp == 3) { n = rlen < sizeof buf ? rlen : sizeof buf; memcpy(buf, raw, n); }
        else                    n = gd_unpack_mask(raw, rlen, buf, sizeof buf, 1);
        free(raw);
        static uint8_t fbb[GD_W * GD_H], scr[GD_SCRATCH];
        Gd gd;
        if (gd_init(&gd, gdir, fbb, scr, NULL)) { fprintf(stderr, "no gdmcga\n"); return 1; }
        gd_set_palette(&gd, art->pal);
        int w = 0, h = 0;
        for (int i = 0; i < art->nparts; i++) {
            if (art->part[i].wbytes * 4 > w) w = art->part[i].wbytes * 4;
            h += (art->part[i].rows + 1) * art->part[i].count;
        }
        h -= 1;
        /* the same background grp2png leaves between sub-images */
        uint8_t *rgb = malloc((size_t)w * h * 3);
        for (int i = 0; i < w * h; i++) { rgb[i*3] = 20; rgb[i*3+1] = 20; rgb[i*3+2] = 60; }
        static uint8_t rowbuf[0x20000];
        int y0 = 0;
        for (int i = 0; i < art->nparts; i++)
            for (int f = 0; f < art->part[i].count; f++) {
                gd_art_rows(buf, art->part[i].off + (unsigned)f * art->part[i].stride,
                            art->part[i].wbytes, art->part[i].rows, art->part[i].mode, rowbuf);
                for (int r = 0; r < art->part[i].rows; r++)
                    for (int x = 0; x < art->part[i].wbytes * 4; x++) {
                        const uint8_t *cc = gd.dac[rowbuf[(size_t)r * art->part[i].wbytes * 4 + x]];
                        uint8_t *p = rgb + (((size_t)(y0 + r) * w) + x) * 3;
                        p[0] = cc[0]; p[1] = cc[1]; p[2] = cc[2];
                    }
                y0 += art->part[i].rows + 1;
            }
        int rc = png_write_rgb(gd_art_path, rgb, w, h);
        fprintf(stderr, "%s: %zu bytes unpacked, %dx%d -> %s\n", art->name, n, w, h, gd_art_path);
        free(rgb); gd_free(&gd);
        return rc ? 1 : 0;
    }
    sh->user = &a; sh->present = present; sh->town_present = town_present; sh->side = side_fight; sh->town_side = side_town;
    if (a.trace_dir) {
        if (MKDIR(a.trace_dir) && errno != EEXIST) { fprintf(stderr, "cannot create %s\n", a.trace_dir); return 1; }
        char path[1100];
        snprintf(path, sizeof path, "%s/frames.jsonl", a.trace_dir);
        a.trace_f = fopen(path, "w");
        if (!a.trace_f) { fprintf(stderr, "cannot write %s\n", path); return 1; }
        sh->frame_end = trace_fight_end; sh->town_frame_end = trace_town_end;
        wait_clock.fn = trace_wait;
    }
    if (a.state_save && !a.trace_f) { fprintf(stderr, "--state-save-at needs --trace DIR\n"); return 2; }
    if (a.n_st_ev && !a.trace_f) { fprintf(stderr, "--state-inject needs --trace DIR\n"); return 2; }
    /* #52 step 2: the frame_done hook runs at the true end of every frame; it
     * writes a --state-save-at blob (step 1) and any queued interactive save or
     * load (the keys, or --state-inject).  Installed whichever front end this is. */
    sh->frame_done = state_frame_done;
    /* audio before shell_init: loading a map starts its score (shell.c).  A
     * headless run without --dump-audio never opens it, so `make verify` and
     * the scripted runs stay silent and do no extra work. */
    a.audio_cur = audio_backend;
    if (want_audio && (!a.headless || wav_path)) {
        audio_init(gdir, audio_backend, wav_path == NULL && !a.headless);
        if (!music_on) audio_music_enable(0);       /* #42: the config's F1 state */
        if (!sfx_on)   audio_sfx_enable(0);         /* ... and F2 */
        if (wav_path) {
            if (audio_dump_open(wav_path)) { fprintf(stderr, "cannot write %s\n", wav_path); return 1; }
            a.dump_audio = 1;
            fprintf(stderr, "[audio] %s -> %s (%.1f ms per frame)\n", audio_backend_name(), wav_path, a.frame_ms);
        }
    }
    /* GAME.BIN A080: given no command-line argument the boot path jumps
     * straight into opdemo, *before* it reads any level record, which is why
     * the prologue is silent until the title starts zopn.msd (docs/CUTSCENES.md
     * §2).  The port has to build its scaffold Game first, and the map record's
     * score (shell_load_enemy_banks -> fight.bin 7E93) would then play over the
     * demo (#37) -- hold it until the real level entry below. */
    audio_music_hold(1);
    /* #55 step 2: save sync, interactive SDL runs only (a --script/--trace/--save/
     * --screenshot/harness run never syncs and never shows the dialog).  The pull
     * comes before shell_init, so nothing reads the game folder first. */
    {
        int sl_want = 0;
        const SyncRunner *sl_run = NULL;
#ifdef HAVE_SDL
        sl_want = !a.headless && !a.script && !save_now && !a.trace_dir && !pilot_route
                  && !a.state_save && !a.state_load && !a.n_st_ev;
        sl_run = &sync_runner;
#endif
        if (synclife_begin(&g_sl, sl_want, &cfg, cfgpath, gdir, sl_run) != SL_OFF) player_usr_saved_hook = on_usr_saved;
    }
    if (shell_init(sh, gdir, map_idx)) return 1;
    Game *g = &sh->g;
    if (a.trace_f) g->harness_rng = 1;                                  /* HARNESS §3: no +20 stir */
    g->fix_feather = (uint8_t)a.fix_feather;                            /* #150: off unless --fix-feather (or fix_feather=1 when not headless) */
    {   /* #126 step 4, debug only (not a player setting, not in --help): ZEL_RING_EXTRA=E runs every cavern map
         * that is wide enough with a ring of 36 + 2E columns (game_wide_for_map).  The trace is the original's
         * 36-column E000, so --trace forces 0 (ZEL_RING_EXTRA=0 with --trace is the "forced, E = 0" check of
         * docs/WIDESCREEN.md §5). */
        const char *re = getenv("ZEL_RING_EXTRA");
        a.ring_dbg = -1;
        if (re && *re) {
            char *end; long e = strtol(re, &end, 10);
            if (*end || e < 0 || e > WIDE_E_MAX) { fprintf(stderr, "ZEL_RING_EXTRA: 0..%d\n", WIDE_E_MAX); return 2; }
            if (e && a.trace_f) { fprintf(stderr, "[debug] ZEL_RING_EXTRA=%ld ignored: --trace runs the original 36-column ring\n", e); e = 0; }
            a.ring_dbg = (int)e;
            if (e) fprintf(stderr, "[debug] ZEL_RING_EXTRA=%ld: a %ld-column ring in the caverns wide enough for it\n", e, (long)RING_W_OF(e));
        }
        g->wide_req = (uint8_t)wide_sim_e(&a);                          /* #126 step 5: --wide / wide= run the wide simulation */
    }

    snprintf(g->player_name, sizeof g->player_name, "%s", save_name);    /* FF6C..FF73 */
    if (load_name && player_load_usr(g, sh->dir, load_name) == 0) {      /* town.bin 7592 restore_game */
        /* 7695 leaves the chosen file's name in FF6C (75C6 builds NAME.USR
         * from it, NUL-padded to 8): DOS's directory listing gives it upper
         * case.  Any later "Record Experience" writes back to that name. */
        const char *b = load_name;
        for (const char *c = load_name; *c; c++) if (*c == '/' || *c == '\\') b = c + 1;
        memset(g->player_name, 0, sizeof g->player_name);
        for (int i = 0; i < 8 && b[i] && b[i] != '.'; i++)
            g->player_name[i] = (char)toupper((unsigned char)b[i]);
        fprintf(stderr, "[save] %s.usr restored: LIFE %u/%u, level %u, EXP %u, GOLD %u\n",
                load_name, g->hp, g->max_hp, g->level, g->exp, (unsigned)g->gold);
    }
    else if (load_name) fprintf(stderr, "[save] cannot read %s.usr\n", load_name);
    /* town.bin 7592 restarts GAME.BIN, which loads the map [C4] names (A1CB)
     * and jumps into town.bin's boot entry: a restore always resumes in the
     * town the page records, at the column it records. */
    int restored_town = (load_name && start_in_town < 0 && (g->page[0xC4] & 0x80)) ? (g->page[0xC4] & 0x7F) : -1;
    if (restored_town >= 0) start_in_town = restored_town;
    if (dbg_sword >= 0)  g->sword = (uint8_t)dbg_sword;                  /* [92] */
    if (dbg_shield >= 1 && dbg_shield <= 6) {                            /* [93]/[94]/[96] */
        g->shield = (uint8_t)dbg_shield;
        g->shield_hp = SHIELD_HP[dbg_shield - 1];                        /* armrpro A6BF */
        g->page[P_SHIELD_MAX] = (uint8_t)g->shield_hp;
        g->page[P_SHIELD_MAX + 1] = (uint8_t)(g->shield_hp >> 8);
    } else if (dbg_shield == 0) g->shield = 0;
    if (dbg_level >= 0)  g->level = (uint8_t)dbg_level;                  /* [8D] */
    if (dbg_exp >= 0)    g->exp = (uint16_t)dbg_exp;                     /* [8E] */
    if (dbg_life >= 0)   { g->max_hp = (uint16_t)dbg_life; g->hp = g->max_hp; }   /* [B2]/[90] */
    if (dbg_gold >= 0)   g->gold = (uint32_t)dbg_gold;                   /* [85..87] */
    if (dbg_bank >= 0)   page_set_gold24(g->page, P_BANK_HI, (uint32_t)dbg_bank & 0xFFFFFF);   /* [88..8A] */
    if (dbg_keys >= 0)   g->keys = (uint8_t)dbg_keys;                    /* [98] */
    if (dbg_worn >= 1 && dbg_worn <= 5) {                               /* [9E] worn, [A1..A5] the bag */
        int k, have = 0;
        g->shoes = (uint8_t)dbg_worn;
        for (k = 0; k < 5; k++) if (g->page[0xA1 + k] == dbg_worn) have = 1;
        for (k = 0; k < 5 && !have; k++) if (!g->page[0xA1 + k]) { g->page[0xA1 + k] = (uint8_t)dbg_worn; have = 1; }
    }
    if (dbg_potions) {                                                  /* [A6..AA] = drug id + 1 */
        int n = 0;
        for (const char *c = dbg_potions; *c && n < 5; ) {
            if (*c >= '0' && *c <= '9') { g->page[0xA6 + n++] = (uint8_t)(*c - '0' + 1); }
            while (*c && *c != ',') c++;
            if (*c) c++;
        }
    }
    if (dbg_spells) {                                                   /* [BB..C1] */
        for (const char *c = dbg_spells; *c; ) {
            if (*c >= '1' && *c <= '7') g->page[0xBB + (*c - '1')] = 0xFF;
            while (*c && *c != ',') c++;
            if (*c) c++;
        }
    }
    if (dbg_magic_sel) {                                                /* [9D] selected, [AB..], [B4..], learned [BB..] */
        int k = dbg_magic_sel - 1;
        g->magic_sel = (uint8_t)dbg_magic_sel; g->page[0x9D] = (uint8_t)dbg_magic_sel;
        g->magic_count[k] = g->magic_max[k] = (uint8_t)dbg_magic_n;
        g->page[0xAB + k] = g->page[0xB4 + k] = (uint8_t)dbg_magic_n; g->page[0xBB + k] = 0xFF;
    }
    if (dbg_sages >= 0) g->page[0xE5] = (uint8_t)dbg_sages;             /* --sages: kenjpro's first-visit bits */
    for (int f = 0; f < nflags; f++) {                                   /* --flag */
        g->page[flag_at[f]] = flag_val[f];
        if (flag_at[f] == 0x49) g->jashiin_defeated = flag_val[f];
    }
    player_page_push(g);
    shell_load_enemy_banks(sh, &sh->maps[0]);
    int explicit_pos = pos_col >= 0;
    if (pos_col < 0) {
        if (map_idx == 0) { pos_col = 61; pos_row = 7; }                 /* mrmp.mdt cavern entry (61,7): the MURALLA door */
        else if (sh->maps[0].start_col != 0xFFFF) { pos_col = sh->maps[0].start_col; pos_row = sh->maps[0].start_row; }
        else { pos_col = 16; pos_row = sh->maps[0].row_bias; }
    }
    game_place(g, pos_col, pos_row, 0);
    if (g->boss_room && !explicit_pos) game_boss_room_intro(g);          /* 61A8 */
    fprintf(stderr, "%s: cavern %d, %d columns, tileset MPP%c; hero at (%d,%d), scroll (%d,%d)\n", sh->maps[0].name,
            sh->maps[0].cavern, sh->maps[0].width, "123456789AB"[sh->maps[0].tileset], game_hero_map_col(g),
            game_hero_map_row(g), g->scroll_col, g->scroll_row);

#ifdef HAVE_SDL
    if (!a.headless) {
#ifdef __ANDROID__
        SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");   /* Back pauses (SDLK_AC_BACK) instead of closing the app */
#endif
        if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
        /* a controller is a nicety, not a requirement: if the subsystem will
         * not start, the keyboard path is untouched */
        if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0)
            for (int j = 0; j < SDL_NumJoysticks(); j++) pad_open(&a, j);
#ifdef __ANDROID__
        /* #139: a phone shows its controls from the start (portrait: the panel under the
         * picture) unless a controller is already there; Auto still hides them on pad use */
        if (a.touch.mode == TOUCH_AUTO && !a.pad) a.touch.visible = 1;
        platform_set_orientation(a.landscape);              /* before the window: ZeliardActivity locks it */
#endif
        int vw, vh, vscale = a.scale;
        video_size(a.video, &vw, &vh);
        /* the 640- and 720-px-wide modes are already twice as wide as MCGA, so
         * --scale keeps meaning "how big is a game pixel", not "how big is the
         * window": halve it for them so the default 3 is not a 2160-px window */
        if (vw > FB_W && vscale > 1) vscale = (vscale + 1) / 2;
        /* Present at the shape the driver's monitor had, not at the shape of
         * its framebuffer.  320x200 on a 4:3 screen was 1:1.2 pixels, so a 1:1
         * blit -- which is what this did until now, and for every mode at
         * 320x200's logical size at that -- is about 20% too wide.  SDL
         * letterboxes the difference itself.  The framebuffer is untouched:
         * `make verify` renders headlessly through video_to_rgb and never
         * reaches this path. */
        int lw, lh;
        window_logical(&a, &lw, &lh);                               /* #126: open at the wide view's shape */
        Uint32 wflags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
#ifdef __EMSCRIPTEN__
        wflags &= ~(Uint32)SDL_WINDOW_RESIZABLE;     /* the page scales the canvas with CSS; SDL would resize its buffer to the browser window */
#endif
#ifndef __EMSCRIPTEN__
        if (a.fullscreen) wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP;   /* web: the page does it (see web_fs_toggle) */
#endif
        a.win = SDL_CreateWindow("Zeliard port", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                 lw * vscale, lh * vscale, wflags);
#ifdef __EMSCRIPTEN__
        a.ren = SDL_CreateRenderer(a.win, -1, SDL_RENDERER_ACCELERATED);    /* no vsync: frame_wait paces, ASYNCIFY yields */
#else
        a.ren = SDL_CreateRenderer(a.win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
#endif
        if (!a.ren) a.ren = SDL_CreateRenderer(a.win, -1, 0);
        /* no SDL_RenderSetLogicalSize: present.c computes the letterbox rect
         * itself so the integer and sharp-bilinear filters can differ (#53) */
        a.tex = SDL_CreateTexture(a.ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, vw, vh);
        a.tex_w = vw; a.tex_h = vh;
        fclock_follow(&a);                          /* #161: the display frame clock, if smooth or the step lock is on */
#ifdef ZEL_MENU
        menu_setup(&a);
#endif
#ifdef __EMSCRIPTEN__
        window_follow_view(&a);                     /* #137: tell the page the picture's shape */
#endif
    }
#else
    if (!a.headless) { fprintf(stderr, "built without SDL2: running headless (use --screenshot / --script)\n"); a.headless = 1; }
#endif
    /* #52 step 2: where the slot files live.  SDL builds use the player's data
     * dir (SDL_GetPrefPath("awkto","zeliard")); a headless build, or one where
     * SDL cannot name it, falls back to a states/ folder beside the game files.
     * --state-dir overrides both (the tests use it). */
    {
        char pref[CONFIG_PATH_MAX]; pref[0] = 0;
#ifdef HAVE_SDL
        if (!a.headless) {
            char *p = SDL_GetPrefPath("awkto", "zeliard");
            if (p) { snprintf(pref, sizeof pref, "%s", p); SDL_free(p); }
        }
#endif
        /* only touch the filesystem when save/load is actually in play: a plain
         * headless run (make verify, a scenario) must not create directories */
        if (!a.headless || a.state_dir_opt || a.n_st_ev) {
            if (statekeys_dir(&a.sk, a.state_dir_opt, pref[0] ? pref : NULL, sh->dir) != 0)
                fprintf(stderr, "[state] no states directory (save/load disabled)\n");
            else if (a.verbose)
                fprintf(stderr, "[state] states directory: %s\n", a.sk.dir);
        }
    }
#ifdef HAVE_SDL
    if (g_sl.state == SL_ASK) {          /* the key is unlinked and both sides have a save: ask, before the town loads */
        synclife_resolve(&g_sl, sync_ask_modal(&a));
        if (g_sl.state == SL_OFF) player_usr_saved_hook = NULL;
    }
#endif
    if (a.headless && a.shot_path && a.shot_frame == 0) a.shot_frame = 1;
    if (music_force >= -1) audio_music_force(music_force);     /* --music N: pin one score (-1 = effects only) */

    /* GAME.BIN A080: no command-line argument -> [FF77] = 0xFF and jmp into
     * opdemo, which reloads GAME.BIN when it is done (opdemo 6A41). */
    if (a.intro && !save_now) {
        run_cutscenes(&a, sh->dir);
        if (a.trace_f && !a.intro_only) a.intro_only = 1;       /* --intro --trace: the opening is the whole trace (#34) */
        if (a.intro_only) { audio_shutdown(); shell_free(sh);
            if (a.trace_f) { fclose(a.trace_f); fprintf(stderr, "[trace] %u frames -> %s/frames.jsonl\n", a.trace_n, a.trace_dir); }
            /* --intro-act is a tool run: it never writes the player's config */
#ifdef HAVE_SDL
            touch_shutdown(&a.touch);
            present_shutdown();
            if (a.tex) SDL_DestroyTexture(a.tex);
            if (a.ren) SDL_DestroyRenderer(a.ren);
            if (a.win) SDL_DestroyWindow(a.win);
            if (!a.headless) SDL_Quit();
#endif
            return 0; }
        a.quit = 0; a.shot_path = a.intro_act ? a.shot_path : NULL;
    }

    /* the demo has handed back (opdemo 6A41): from here on a level entry may
     * start its score, exactly as fight.bin 6085/60D8 and town.bin 60A9 do. */
    audio_music_hold(0);

    if (start_in_town >= 0) {
        if (!shell_enter_town(g, start_in_town, town_col, 0)) return 1;   /* -> audio_music */
        if (cave_poke) {                           /* harness start option, the oracle's ORACLE_CAVE */
            long v[5]; char *e = NULL; const char *q = cave_poke; int n = 0;
            for (; n < 5; n++) { v[n] = strtol(q, &e, 0); if (e == q) break; q = (*e == ',') ? e + 1 : e; }
            TownMap *tm = &sh->tmap;
            if (n != 5 || v[0] < 0 || v[0] >= tm->ncaves || !tm->raw) {
                fprintf(stderr, "--cave: want I,COL,ROW,SIDE,MAP naming one of this town's %d cave records\n", tm->ncaves);
                return 2;
            }
            TownCave *c = &tm->caves[v[0]];
            c->col = (uint16_t)v[1]; c->row = (uint8_t)v[2]; c->side = (uint8_t)v[3]; c->map = (uint8_t)v[4];
            size_t o = (size_t)((tm->raw[0xB] | tm->raw[0xC] << 8) - 0xC000) + 5 * (size_t)v[0];   /* the C000 image too */
            if (o + 5 <= tm->rawlen) {
                tm->raw[o] = (uint8_t)v[1]; tm->raw[o + 1] = (uint8_t)(v[1] >> 8); tm->raw[o + 2] = (uint8_t)v[2];
                tm->raw[o + 3] = (uint8_t)v[3]; tm->raw[o + 4] = (uint8_t)v[4];
            }
            fprintf(stderr, "[cave] record %ld := col %ld row %ld side %ld map %02lX\n", v[0], v[1], v[2], v[3], v[4]);
        }
        if (town_scr >= 0) {                       /* exact scroll/hero placement for make verify */
            sh->town.scroll_col = town_scr;
            /* the Muralla captures --town-scr reproduces were all reached by
             * holding Right from Felishika's Castle, and the backdrop painter
             * last ran there, at the castle's own entry scroll of 30 (STDPLY
             * [80]).  So the strips have been rotated once per column for the
             * 48 columns of cmap left of its right edge (114 - 0x24 - 30) plus
             * `town_scr` columns of Muralla -- town.c's blit_strip. */
            sh->town.back_steps = 48 + town_scr;
            if (town_col >= 0) sh->town.hero_scr_col = town_col - 4 - town_scr;
            town_npc_markers_reset(&sh->town);
        }
        /* GAME.BIN A1CB jumps into town.bin at 601E with the page already
         * holding the hero's town position -- [80] scroll_col, [83]
         * hero_scr_col -- which is STDPLY.BIN's 30 / 10 on a new game and the
         * saved pair after an F7 restore.  The map's own C013 start column is
         * the *death* return (99F4), not this one.  The page only speaks for
         * the town its [C4] names (0x80 = Felishika's Castle in STDPLY), so
         * `--town N` for any other town still uses that map's C013. */
        if (town_col < 0 && town_scr < 0 && (g->page[0xC4] & 0x80)
            && (g->page[0xC4] & 0x7F) == start_in_town) {
            town_page_pull(&sh->town);
            fprintf(stderr, "[town] the page places the hero at column %d (scroll %d)\n",
                    town_hero_col(&sh->town), sh->town.scroll_col);
        }
        if (town_anim >= 0) { sh->town.hero_anim = (uint8_t)town_anim; sh->town.hero_flags = (uint8_t)town_face; }
        if (npc_i >= 0 && npc_i < sh->tmap.nnpcs) {
            sh->tmap.npcs[npc_i].anim = (uint8_t)(npc_f & 3);
            sh->tmap.npcs[npc_i].sprite = (uint8_t)(((npc_f >> 3) & 7) | ((npc_f & 4) ? 0 : 0x80));
            sh->tmap.npcs[npc_i].type = 7;
        }
    } else {
        audio_music((sh->maps[0].lvl_flags >> 1) & 0x0F);        /* fight.bin 7E93 */
        game_first_frame(g);
    }
    if (save_now) {                     /* kenjpro A862 without walking to a Sage */
        if (sh->in_town) town_page_push(&sh->town); else player_page_push(g);
        if (player_save_usr(g, sh->dir, save_now)) { fprintf(stderr, "[save] cannot write %s.usr\n", save_now); return 1; }
        fprintf(stderr, "[save] %s/%s.usr: map %02X, town column %d, LIFE %u/%u, level %u, EXP %u, GOLD %u\n",
                sh->dir, save_now, g->page[0xC4], sh->in_town ? town_hero_col(&sh->town) : -1,
                g->hp, g->max_hp, g->level, g->exp, (unsigned)g->gold);
        /* --save is a tool run (scenario start saves): it never writes the player's config */
        audio_shutdown();
        shell_free(sh);
        return 0;
    }
    static Play pilot;                  /* --pilot: big (the nav graph), not on the stack */
    static PStep pilot_steps[64];
    if (pilot_route) {
        char err[128];
        if (!a.trace_f) { fprintf(stderr, "--pilot needs --trace DIR (it drives the harness boundaries)\n"); return 2; }
        if (a.script) { fprintf(stderr, "--pilot and --script are exclusive\n"); return 2; }
        if (play_parse_route(pilot_route, pilot_steps, 64, err, sizeof err) < 0) { fprintf(stderr, "--pilot: %s\n", err); return 2; }
        pilot.verbose = a.verbose;
        if (play_attach(&pilot, sh, pilot_steps, 0) < 0) { fprintf(stderr, "[pilot] FAILED: %s\n", pilot.msg); return 1; }
        a.pilot = &pilot;
        if (emit_path && !(a.emit_f = fopen(emit_path, "w"))) { fprintf(stderr, "cannot write %s\n", emit_path); return 1; }
    }
    /* --state-load: rebuild the saved engine state, continue the trace at N+1
     * and apply the boundary's own token before the first continued frame. */
    if (a.state_load) {
        if (!a.trace_f) { fprintf(stderr, "--state-load needs --trace (it continues the trace numbering)\n"); return 2; }
        SavestateMeta meta;
        if (savestate_load(sh, a.state_load, &meta)) return 1;
        if (sh->g.wide) { fprintf(stderr, "--state-load: %s has a %d-column ring; --trace needs the original 36\n", a.state_load, ring_w(&sh->g)); return 2; }
        a.trace_n = meta.frame + 1;
        a.rng_mark = meta.rng_calls;
        fprintf(stderr, "[state] loaded %s: continues at frame %u\n", a.state_load, a.trace_n);
        harness_advance(&a);
    }
    while (!a.quit) {
        shell_frame(sh);
        if (shop_exit_request) a.quit = 1;      /* sage "No" (kenjpro A934) / the ending (omoypro A0A9) */
    }
    if (shop_exit_request == SHOP_EXIT_ENDING && !(a.trace_f && a.trace_done)) {      /* enddemo.bin, never to return */
        a.quit = 0; a.ending = 1;
        run_cutscenes(&a, sh->dir);
    }
    int rc = 0;
    if (a.pilot) {                      /* --pilot / --emit-script */
        emit_flush(&a);
        if (a.emit_f) { fputc('\n', a.emit_f); fclose(a.emit_f); }
        if (a.pilot_state != 1) {
            if (a.pilot_state == 0) fprintf(stderr, "[pilot] stopped before the route was done (step %d)\n", pilot.step);
            rc = 1;
        } else if (a.emit_f) fprintf(stderr, "[pilot] %u token-frames -> %s\n", a.trace_n - 1, emit_path);
    }

    if (a.trace_f && shop_exit_request == SHOP_EXIT_GAME && !a.trace_done) {
        /* the game exited to DOS (INT 21h/4Ch, AL 0) in the frame being played:
         * the oracle's last line; the input is the token that frame was played with */
        Town *tw = &a.sh.town;
        char in[12];
        trace_input_token(in, tw->dirs, tw->buttons, tw->menu_key);
        if (a.trace_char) {
            size_t n = in[0] == '.' ? 0 : strlen(in);
            in[n] = '\''; in[n + 1] = a.trace_char == 0x08 ? '<' : (char)a.trace_char; in[n + 2] = 0;
        }
        trace_write_exit(a.trace_f, a.trace_n, g->rng_calls - a.rng_mark, in, 0);
        a.trace_n++;
    }
    if (a.trace_f) {
        fclose(a.trace_f);
        fprintf(stderr, "[trace] %u frames -> %s/frames.jsonl\n", a.trace_n, a.trace_dir);
    }
    fprintf(stderr, "stopped after %u frames: hero map (%d,%d), LIFE %u/%u, EXP %u, GOLD %u, %u hazard frames, %u deaths\n",
            g->frame_no, game_hero_map_col(g), game_hero_map_row(g), g->hp, g->max_hp, g->exp, (unsigned)g->gold,
            g->hazard_frames, g->deaths);
    synclife_finish(&g_sl);             /* #55: wait for a push in flight, then push what is still unsent */
    if (!a.headless) { config_capture(&cfg, &a, sh->dir, audio_backend, dir != NULL || cfg.dir[0] != 0); config_save(&cfg); }
    audio_shutdown();
    shell_free(sh);
#ifdef HAVE_SDL
    touch_shutdown(&a.touch);
    present_shutdown();
    if (a.tex) SDL_DestroyTexture(a.tex);
    if (a.ren) SDL_DestroyRenderer(a.ren);
    if (a.win) SDL_DestroyWindow(a.win);
    if (!a.headless) SDL_Quit();
#endif
    return rc;
}
