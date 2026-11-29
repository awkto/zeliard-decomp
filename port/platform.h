/* platform.h -- the few things the port asks of the phone it runs on (#139 step 2).
 *
 * On Android these call into ZeliardActivity (packaging/android) through JNI:
 * a short haptic tick when a touch control is pressed, and the screen
 * orientation (portrait, the default, or landscape).  Everywhere else they do
 * nothing and say so (the desktop emulates the orientation itself by turning
 * the window; see main.c).  Presentation only: nothing here touches the engine. */
#ifndef ZEL_PLATFORM_H
#define ZEL_PLATFORM_H

/* 1 when this build can do it (Android), 0 when the call is a no-op. */
int platform_has_haptics(void);
int platform_has_orientation(void);

/* A short tick, like a keyboard key press. */
void platform_haptic_tick(void);
/* Lock the screen to portrait (0) or landscape (1), either way up. */
void platform_set_orientation(int landscape);

#endif
