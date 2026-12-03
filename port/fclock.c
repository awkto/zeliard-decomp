/* fclock.c -- the native builds' display frame clock (#161); see fclock.h. */
#include "fclock.h"
#if defined(HAVE_SDL) && !defined(__EMSCRIPTEN__)
#include <SDL.h>
#include <stdlib.h>
#include "smooth.h"
#ifdef __ANDROID__
#include <dlfcn.h>
#include <time.h>
#endif

static struct {
    int        init, forced, want, source;
    double     nominal;                 /* the display mode's period (or ZEL_DISPLAY_HZ's) */
    SmoothGrid grid;                    /* the timer / present source's frames */
    SDL_mutex *mu;
    SDL_cond  *cv;                      /* a choreographer frame began */
#ifdef __ANDROID__
    SDL_cond  *wcv;                     /* `want` went on: the looper thread posts a callback again */
    SmoothVsync vs;                     /* the choreographer's measured period */
    uint32_t   c_no;
    double     c_ts, want_t;
    int        c_ok, c_posted, c_started;
    void      *ch;
#endif
} fc;

static double now_ms(void) { return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency(); }

static void fc_init(void)
{
    if (fc.init) return;
    fc.init = 1;
    fc.nominal = 1000.0 / 60;
    const char *e = getenv("ZEL_DISPLAY_HZ");
    if (e && *e) {
        double hz = atof(e);
        if (hz >= 20 && hz <= 1000) { fc.forced = 1; fc.nominal = 1000.0 / hz; }
    }
    fc.grid.period = fc.nominal; fc.grid.ts = now_ms(); fc.grid.no = 1;
    fc.source = fc.forced ? FCLOCK_TIMER : FCLOCK_PRESENT;
    fc.mu = SDL_CreateMutex();
    fc.cv = SDL_CreateCond();
}

int fclock_forced(void) { fc_init(); return fc.forced; }

/* re-anchor the grid at its current frame with a new period (no frame number goes back) */
static void grid_period(double p)
{
    double t = now_ms();
    uint32_t n = smooth_grid_frame_at(&fc.grid, t);
    fc.grid.ts = smooth_grid_time_of(&fc.grid, n); fc.grid.no = n; fc.grid.period = p;
}

void fclock_set_nominal(double period_ms)
{
    fc_init();
    if (fc.forced || period_ms < 1 || period_ms > 100) return;
    if (period_ms > fc.nominal - 0.01 && period_ms < fc.nominal + 0.01) return;
    fc.nominal = period_ms;
    if (fc.source != FCLOCK_CHOREO) grid_period(period_ms);
}

#ifdef __ANDROID__
/* ---- AChoreographer, looked up at run time (API 24; postFrameCallback64 API 29) ---- */
typedef void (*ch_cb)(long, void *);
typedef void (*ch_cb64)(int64_t, void *);
static void *(*p_get)(void);
static void (*p_post)(void *, ch_cb, void *);
static void (*p_post64)(void *, ch_cb64, void *);
static void *(*p_prepare)(int);
static int (*p_poll)(int, int *, int *, void **);

static int64_t mono_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec; }

static void choreo_post(void);
static void on_frame(int64_t ft_ns)
{
    /* the vsync time is CLOCK_MONOTONIC; the main loop's clock is SDL's performance counter: carry it across now */
    double perf = now_ms();
    double ts = perf - (double)(mono_ns() - ft_ns) / 1e6;
    SDL_LockMutex(fc.mu);
    if (fc.c_ok && ts > fc.c_ts) {
        int k = (int)((ts - fc.c_ts) / fc.vs.period + 0.5);   /* a refresh the callback thread missed still counts */
        fc.c_no += (uint32_t)(k < 1 ? 1 : k > 600 ? 1 : k);
    } else if (!fc.c_ok) fc.c_no++;
    if (!fc.c_ok || ts > fc.c_ts) { smooth_vsync_update(&fc.vs, ts); fc.c_ts = ts; }
    fc.c_ok = 1;
    fc.c_posted = 0;
    if (fc.want) choreo_post();
    SDL_CondBroadcast(fc.cv);
    SDL_UnlockMutex(fc.mu);
}
static void cb_long(long t, void *d) { (void)d; on_frame(sizeof(long) >= 8 ? (int64_t)t : smooth_ts_unwrap32(mono_ns(), (uint32_t)t)); }
static void cb_64(int64_t t, void *d) { (void)d; on_frame(t); }
static void choreo_post(void)               /* fc.mu held */
{
    if (!fc.ch || fc.c_posted) return;
    if (p_post64) p_post64(fc.ch, cb_64, NULL); else p_post(fc.ch, cb_long, NULL);
    fc.c_posted = 1;
}

static int choreo_thread(void *u)
{
    (void)u;
    void *lp = p_prepare(1);                     /* ALOOPER_PREPARE_ALLOW_NON_CALLBACKS */
    void *ch = lp ? p_get() : NULL;
    SDL_LockMutex(fc.mu);
    fc.ch = ch;
    SDL_UnlockMutex(fc.mu);
    if (!ch) return 0;                           /* fclock_wait falls back to the timer */
    for (;;) {
        SDL_LockMutex(fc.mu);
        while (!fc.want) SDL_CondWait(fc.wcv, fc.mu);
        choreo_post();
        SDL_UnlockMutex(fc.mu);
        p_poll(100, NULL, NULL, NULL);           /* runs the frame callbacks on this thread */
    }
    return 0;
}

static void choreo_start(void)
{
    fc.c_started = 1;
    void *lib = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return;
    p_get     = (void *(*)(void))dlsym(lib, "AChoreographer_getInstance");
    p_post    = (void (*)(void *, ch_cb, void *))dlsym(lib, "AChoreographer_postFrameCallback");
    p_post64  = (void (*)(void *, ch_cb64, void *))dlsym(lib, "AChoreographer_postFrameCallback64");
    p_prepare = (void *(*)(int))dlsym(lib, "ALooper_prepare");
    p_poll    = (int (*)(int, int *, int *, void **))dlsym(lib, "ALooper_pollOnce");
    if (!p_get || (!p_post && !p_post64) || !p_prepare || !p_poll) { SDL_Log("[video] frame clock: no AChoreographer, the timer paces"); return; }
    fc.wcv = SDL_CreateCond();
    smooth_vsync_init(&fc.vs);
    fc.vs.period = fc.nominal;
    SDL_Thread *th = SDL_CreateThread(choreo_thread, "zel-choreo", NULL);
    if (!th) return;
    SDL_DetachThread(th);
    fc.source = FCLOCK_CHOREO;
    SDL_Log("[video] frame clock: AChoreographer%s", p_post64 ? " (64-bit callback)" : "");
}

/* no choreographer frame half a second after asking: it does not work here; the timer takes over for good */
static void choreo_check(double t)
{
    if (fc.source != FCLOCK_CHOREO || fc.c_ok || !fc.want_t || t - fc.want_t < 500) return;
    fc.source = FCLOCK_TIMER;
    fc.grid.ts = t; fc.grid.period = fc.nominal;
    SDL_Log("[video] frame clock: no choreographer frames, the timer paces");
}
#endif

void fclock_want(int on)
{
    fc_init();
    on = on != 0;
#ifdef __ANDROID__
    if (on && !fc.c_started && !fc.forced) choreo_start();
    SDL_LockMutex(fc.mu);
    if (on && !fc.want) fc.want_t = now_ms();
    fc.want = on;
    if (on && fc.wcv) SDL_CondBroadcast(fc.wcv);
    SDL_UnlockMutex(fc.mu);
#else
    fc.want = on;
#endif
}

double fclock_period(void)
{
    fc_init();
#ifdef __ANDROID__
    if (fc.source == FCLOCK_CHOREO && fc.c_ok && fc.vs.period > 0) return fc.vs.period;
#endif
    return fc.grid.period;
}

int fclock_source(void) { fc_init(); return fc.source; }
const char *fclock_source_name(void)
{
    switch (fclock_source()) {
    case FCLOCK_CHOREO:  return "choreographer";
    case FCLOCK_PRESENT: return "present";
    default:             return "timer";
    }
}

void fclock_presented(double t0, double t1, uint32_t no)
{
    fc_init();
    if (fc.source != FCLOCK_PRESENT) return;
    double d = t1 - t0, since = t1 - smooth_grid_time_of(&fc.grid, no);
    /* a present that blocked ended at a refresh: the next frame begins now (a vsync-paced swap is the clock).  Only when
     * that is about a refresh after frame `no` began: a slow present without vsync must not make frames come faster than
     * the display's (the step lock counts them). */
    if (d >= 0.25 * fc.grid.period && since >= 0.75 * fc.grid.period && since < 3 * fc.grid.period) { fc.grid.no = no + 1; fc.grid.ts = t1; }
}

int fclock_wait(uint32_t seen, double timeout_ms, uint32_t *no, double *ts)
{
    fc_init();
    double t = now_ms();
#ifdef __ANDROID__
    choreo_check(t);
    if (fc.source == FCLOCK_CHOREO) {
        int got = 0;
        SDL_LockMutex(fc.mu);
        if (!(fc.c_ok && fc.c_no != seen)) SDL_CondWaitTimeout(fc.cv, fc.mu, (Uint32)(timeout_ms < 1 ? 1 : timeout_ms + 0.5));
        if (fc.c_ok && fc.c_no != seen) { *no = fc.c_no; *ts = fc.c_ts; got = 1; }
        SDL_UnlockMutex(fc.mu);
        if (got) { fc.grid.no = *no; fc.grid.ts = *ts; fc.grid.period = fc.vs.period; }   /* a fallback carries on from here */
        return got;
    }
#endif
    uint32_t want = seen + 1;
    if ((int32_t)(seen - smooth_grid_frame_at(&fc.grid, t)) > 2) { fc.grid.no = seen; fc.grid.ts = t; }   /* numbered by another source: go on from `seen` */
    if ((int32_t)(smooth_grid_frame_at(&fc.grid, t) - seen) <= 0) {
        double tn = smooth_grid_time_of(&fc.grid, want), left = tn - t;
        if ((int32_t)(want - fc.grid.no) < 0) left = 0;
        if (left > timeout_ms) { SDL_Delay((Uint32)(timeout_ms > 1 ? timeout_ms : 1)); return 0; }
        if (left > 0) SDL_Delay((Uint32)(left + 0.999));
        t = now_ms();
    }
    uint32_t n = smooth_grid_frame_at(&fc.grid, t);
    if ((int32_t)(n - seen) <= 0) return 0;
    *no = n; *ts = smooth_grid_time_of(&fc.grid, n);
    return 1;
}

#else  /* no SDL, or the web build (requestAnimationFrame is its clock, #131): nothing to do */
void        fclock_set_nominal(double p) { (void)p; }
void        fclock_want(int on) { (void)on; }
int         fclock_wait(uint32_t seen, double t, uint32_t *no, double *ts) { (void)seen; (void)t; (void)no; (void)ts; return 0; }
double      fclock_period(void) { return 1000.0 / 60; }
int         fclock_source(void) { return FCLOCK_TIMER; }
const char *fclock_source_name(void) { return "none"; }
void        fclock_presented(double t0, double t1, uint32_t no) { (void)t0; (void)t1; (void)no; }
int         fclock_forced(void) { return 0; }
#endif
