/* prompt.h -- Modern UI (#152 step 2): the game's keyboard prompts by pad and touch.
 *
 * Under Modern UI the four prompts that read typed keys also answer the stick and two
 * buttons, so normal play never needs a keyboard:
 *   - F7 "Restore Game / Sure?(Y/N)": OK = Y, BACK = N;
 *   - F7 "Input name:": a slot picker.  Up / Down move the file list and copy the highlighted
 *     name into the box (the original's Up / Down, then Space), OK loads it (Enter), BACK
 *     closes the dialog (the port's Esc); a tap on a row works as before;
 *   - F9 "Speed change / Select 0-9:": Up / Down change a digit shown in the box, OK types
 *     it, BACK closes;
 *   - the sage's "Input name:" (kenjpro A559): the engine's own list and Space pick an
 *     existing name; an empty box gets a default name typed into it, and NEW types the next
 *     free HERO1..HERO9 at any time.
 * OK is the sword (pad A or the sword binding, touch SWORD, Enter); BACK is the magic (pad B
 * or the magic binding, touch MAGIC, Esc).
 *
 * Everything here is a host-side translation into the key codes the dialogs (restore.c,
 * speed.c) already take, or into the characters a keyboard would type into the sage's box
 * (Town.last_ascii, FF29).  Nothing reaches the engine that a keyboard could not send, and
 * none of it runs headless or under --trace.  Pure C, no SDL: test_prompt.c covers it. */
#ifndef ZEL_PROMPT_H
#define ZEL_PROMPT_H
#include <stddef.h>
#include <stdint.h>
#include "restore.h"
#include "speed.h"

/* one host input, whatever device it came from */
enum { PI_NONE = 0, PI_UP, PI_DOWN, PI_LEFT, PI_RIGHT, PI_OK, PI_BACK };

/* F7 under Modern UI: the restore.c keys (RK_*) one input stands for in dialog `state`,
 * into out[0..1]; returns how many (0: the input means nothing there). */
int  prompt_restore_keys(int state, int pin, int out[2]);
/* F7: the picker has just opened.  Highlight the row that holds the name in the box (the
 * player's own file), so OK loads the running game's save and not "Re-Start".  Leaves the
 * dialog alone when no row matches. */
void prompt_restore_highlight(Restore *r);

/* F9 under Modern UI: one input to the dialog.  Up / Right raise the shown digit (faster),
 * Down / Left lower it, OK types it (SPK_DIGIT, *digit), BACK cancels; once the digit is in,
 * any input closes the box (SPK_ANY).  Returns the speed.c key, SPK_NONE when only the
 * shown digit moved. */
int  prompt_speed_key(SpeedDlg *s, int pin, int *digit);

/* The sage's box: the first of HERO1..HERO9 that is not among the `n` names in `files`
 * (each `stride` bytes, NUL-terminated, upper case), into out (9 bytes).  All nine taken:
 * HERO1 (a save always writes over a file of the same name, as the original's does). */
void prompt_default_name(const char *files, size_t stride, int n, char out[9]);
/* The FF29 bytes that make the box read `name`: with `clear`, eight Backspaces first (each
 * removes one character wherever the caret is, kenjpro A827), then the characters.  Returns
 * the count written into out (at most max). */
int  prompt_name_keys(const char *name, int clear, uint8_t *out, int max);

/* The on-screen line that says which control does what (statekeys' OSD font: A-Z 0-9 - / :) */
enum { PH_NONE = 0, PH_YESNO, PH_PICK, PH_NOTFOUND, PH_SPEED, PH_SPEED_DONE, PH_SAGE, PH_SYNC };
enum { PD_KEYS = 0, PD_PAD, PD_TOUCH };
const char *prompt_hint(int ctx, int dev);
/* the hint for the F7 / F9 dialogs as they stand (PH_NONE when neither is up) */
int  prompt_dialog_ctx(int restore_state, int speed_state);

#endif
