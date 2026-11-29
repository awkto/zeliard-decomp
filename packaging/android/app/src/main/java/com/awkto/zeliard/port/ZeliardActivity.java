package com.awkto.zeliard.port;

import android.content.pm.ActivityInfo;
import android.os.Bundle;
import android.view.HapticFeedbackConstants;

import org.libsdl.app.SDLActivity;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;

/** SDLActivity owns the window, input, touch, audio and controllers; the C port
 *  (port/*.c) is built as libmain.so and entered through SDL_main.
 *
 *  #139 step 2: the two things C cannot do by itself, called from port/platform.c
 *  through JNI: a haptic tick on a touch-control press, and the orientation lock.
 *  The setting lives in zeliard.ini (orientation=portrait|landscape, written by the
 *  in-game menu); it is read here too so the very first frame already has the
 *  right shape.  USER_PORTRAIT / USER_LANDSCAPE rather than PORTRAIT / LANDSCAPE:
 *  SDLSurface drops a surface whose shape does not match a plain PORTRAIT or
 *  LANDSCAPE request (the Sonic CD TimeFlash app's finding). */
public class ZeliardActivity extends SDLActivity {
    private static volatile boolean sLandscape;

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        sLandscape = readLandscape();
        setRequestedOrientation(lockFor(sLandscape));
        super.onCreate(savedInstanceState);
    }

    private static int lockFor(boolean landscape) {
        return landscape ? ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE : ActivityInfo.SCREEN_ORIENTATION_USER_PORTRAIT;
    }

    /** orientation=landscape in zeliard.ini (SDL_GetPrefPath is the internal files dir on Android). */
    private boolean readLandscape() {
        File ini = new File(getFilesDir(), "zeliard.ini");
        try (BufferedReader r = new BufferedReader(new FileReader(ini))) {
            String line;
            while ((line = r.readLine()) != null) {
                line = line.trim();
                if (line.startsWith("orientation")) {
                    int eq = line.indexOf('=');
                    if (eq > 0 && line.substring(0, eq).trim().equals("orientation"))
                        return line.substring(eq + 1).trim().equals("landscape");
                }
            }
        } catch (Exception ignored) {
            // no ini yet: the phone default, portrait
        }
        return false;
    }

    /** SDL asks for an orientation when it creates the window (from the window's shape
     *  and SDL_HINT_ORIENTATIONS); the setting decides instead. */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(lockFor(sLandscape));
    }

    /** From C (platform_set_orientation): the in-game menu's Orientation row, applied live. */
    public void zelSetOrientation(int landscape) {
        sLandscape = landscape != 0;
        runOnUiThread(() -> setRequestedOrientation(lockFor(sLandscape)));
    }

    /** From C (platform_haptic_tick): a touch control was pressed.  View haptics need no
     *  permission; FLAG_IGNORE_GLOBAL_SETTING because the in-game toggle is the setting. */
    public void zelHaptic() {
        runOnUiThread(() -> {
            if (mSurface != null)
                mSurface.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP,
                        HapticFeedbackConstants.FLAG_IGNORE_GLOBAL_SETTING);
        });
    }
}
