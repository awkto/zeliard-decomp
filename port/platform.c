/* platform.c -- haptics and orientation on Android (#139 step 2); see platform.h. */
#include "platform.h"

#if defined(HAVE_SDL) && defined(__ANDROID__)
#include <SDL.h>
#include <SDL_system.h>
#include <jni.h>

/* ZeliardActivity.<name>(<sig>) on the running activity; quietly nothing when
 * it is missing (an older APK's Java side), so the C side never crashes on it */
static void call_activity(const char *name, const char *sig, int arg, int has_arg)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject act = (jobject)SDL_AndroidGetActivity();
    if (!env || !act) return;
    jclass cls = (*env)->GetObjectClass(env, act);
    jmethodID m = cls ? (*env)->GetMethodID(env, cls, name, sig) : NULL;
    if (m) {
        if (has_arg) (*env)->CallVoidMethod(env, act, m, (jint)arg);
        else (*env)->CallVoidMethod(env, act, m);
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (cls) (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, act);
}

int  platform_has_haptics(void) { return 1; }
int  platform_has_orientation(void) { return 1; }
void platform_haptic_tick(void) { call_activity("zelHaptic", "()V", 0, 0); }
void platform_set_orientation(int landscape) { call_activity("zelSetOrientation", "(I)V", landscape != 0, 1); }

#else
int  platform_has_haptics(void) { return 0; }
int  platform_has_orientation(void) { return 0; }
void platform_haptic_tick(void) { }
void platform_set_orientation(int landscape) { (void)landscape; }
#endif
