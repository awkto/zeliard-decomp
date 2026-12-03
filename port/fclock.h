/* fclock.h -- a display frame clock for the native builds (#161).  Presentation only.
 *
 * Smooth scrolling (#127) and "Lock step to display" need to know when each display refresh begins, so that a
 * step starts on a refresh, its slide is spread over a whole number of them and exactly one picture goes out per
 * refresh.  The web build has requestAnimationFrame for that (#131); this is the native builds' equivalent:
 *   - Android: the NDK's AChoreographer (API 24+), looked up at run time with dlopen / dlsym (the app's minSdk is
 *     21) and driven from a thread of its own with an ALooper.  Each frame callback's vsync time is the frame's
 *     time.  Without it (an older Android, or no callback within half a second) the timer source below is used.
 *   - Desktop: the vsync'd present.  A present that blocks (vsync on) ends at a refresh, so the next frame begins
 *     when it returns; a present that does not block (vsync off, Xvfb) leaves the timer grid to pace the frames.
 *   - The timer source: a frame grid at the display's period (SDL's display mode; or ZEL_DISPLAY_HZ, a test hook
 *     that also turns the present anchoring off, so a desktop run can stand in for a 120 Hz phone).
 * Frames are numbered; a missed refresh still advances the number, so a count of frames is a count of refreshes.
 * Times are in SDL_GetPerformanceCounter milliseconds (smooth_now_ms in main.c).  SDL-only; not in the web build. */
#ifndef ZEL_FCLOCK_H
#define ZEL_FCLOCK_H
#include <stdint.h>

enum { FCLOCK_TIMER = 0, FCLOCK_PRESENT, FCLOCK_CHOREO };

/* the display's nominal period from SDL (ms); the timer source runs at it until frames are measured */
void        fclock_set_nominal(double period_ms);
/* start (1) or stop (0) the clock; stopped, it costs nothing (Android posts no frame callbacks) */
void        fclock_want(int on);
/* wait at most `timeout_ms` for a frame after `seen` to begin; 1 = one has: *no and *ts are the newest frame */
int         fclock_wait(uint32_t seen, double timeout_ms, uint32_t *no, double *ts);
/* the refresh period in use (measured where the source allows), ms */
double      fclock_period(void);
int         fclock_source(void);
const char *fclock_source_name(void);
/* desktop: a present began at `t0` and returned at `t1` (ms), in frame `no`: a blocking one anchors the grid */
void        fclock_presented(double t0, double t1, uint32_t no);
/* ZEL_DISPLAY_HZ is set (the simulated display): the timer source only, at that rate */
int         fclock_forced(void);

#endif
