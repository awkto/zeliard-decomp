/* prompt.c -- Modern UI's pad / touch answers to the keyboard prompts (prompt.h) */
#include "prompt.h"
#include <stdio.h>
#include <string.h>

int prompt_restore_keys(int state, int pin, int out[2])
{
    switch (state) {
    case RS_CONFIRM:                            /* Sure?(Y/N) */
        if (pin == PI_OK)   { out[0] = RK_YES; return 1; }
        if (pin == PI_BACK) { out[0] = RK_NO;  return 1; }
        return 0;
    case RS_PICK:                               /* the list drives the box */
        switch (pin) {
        case PI_UP:    out[0] = RK_UP;   out[1] = RK_TAKE; return 2;
        case PI_DOWN:  out[0] = RK_DOWN; out[1] = RK_TAKE; return 2;
        case PI_LEFT:  out[0] = RK_LEFT;  return 1;
        case PI_RIGHT: out[0] = RK_RIGHT; return 1;
        case PI_OK:    out[0] = RK_ACCEPT; return 1;
        case PI_BACK:  out[0] = RK_CANCEL; return 1;
        default: return 0;
        }
    case RS_NOTFOUND:                           /* "User File / Not Found": a Space */
        if (pin == PI_OK || pin == PI_BACK) { out[0] = RK_TAKE; return 1; }
        return 0;
    default: return 0;
    }
}

void prompt_restore_highlight(Restore *r)
{
    if (r->state != RS_PICK) return;
    char nm[9]; int n = 0;
    for (; n < 8 && r->name[n] != 0xFF && r->name[n] != 0x60; n++) nm[n] = (char)r->name[n];
    nm[n] = 0;
    if (!n || r->restart) return;               /* "Re-Start" is row 0 already */
    for (int i = 1; i < r->nfiles; i++) {
        if (strcmp(r->files[i], nm)) continue;
        r->sel = i;
        r->top = i < 5 ? 0 : i - 4;
        return;
    }
}

int prompt_speed_key(SpeedDlg *s, int pin, int *digit)
{
    *digit = -1;
    if (s->state == SP_ANY) return pin != PI_NONE ? SPK_ANY : SPK_NONE;
    if (s->state != SP_DIGIT) return SPK_NONE;
    switch (pin) {
    case PI_UP: case PI_RIGHT: if (s->pick < 9) s->pick++; return SPK_NONE;
    case PI_DOWN: case PI_LEFT: if (s->pick > 0) s->pick--; return SPK_NONE;
    case PI_OK: *digit = s->pick < 0 ? 0 : s->pick > 9 ? 9 : s->pick; return SPK_DIGIT;
    case PI_BACK: return SPK_CANCEL;
    default: return SPK_NONE;
    }
}

void prompt_default_name(const char *files, size_t stride, int n, char out[9])
{
    for (int k = 1; k <= 9; k++) {
        snprintf(out, 9, "HERO%d", k);
        int taken = 0;
        for (int i = 0; i < n && !taken; i++) taken = !strcmp(files + (size_t)i * stride, out);
        if (!taken) return;
    }
    snprintf(out, 9, "HERO1");
}

int prompt_name_keys(const char *name, int clear, uint8_t *out, int max)
{
    int n = 0;
    if (clear) for (int i = 0; i < 8 && n < max; i++) out[n++] = 0x08;
    for (int i = 0; i < 8 && name[i] && n < max; i++) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out[n++] = (uint8_t)c;   /* what FF29 can hold */
    }
    return n;
}

const char *prompt_hint(int ctx, int dev)
{
    static const char *const H[][3] = {         /* keys, pad, touch */
        [PH_YESNO]      = { "ENTER: YES   ESC: NO",             "A: YES   B: NO",                     "SWORD: YES   MAGIC: NO" },
        [PH_PICK]       = { "UP/DOWN: CHOOSE   ENTER: LOAD",     "UP/DOWN: CHOOSE   A: LOAD   B: BACK", "SWORD: LOAD   MAGIC: BACK" },
        [PH_NOTFOUND]   = { "SPACE: OK",                         "A: OK",                              "SWORD: OK" },
        [PH_SPEED]      = { "UP/DOWN OR 0-9   ENTER: OK",        "UP/DOWN: SPEED   A: OK   B: BACK",   "STICK: SPEED   SWORD: OK" },
        [PH_SPEED_DONE] = { "ANY KEY: CLOSE",                    "ANY BUTTON: CLOSE",                  "SWORD: CLOSE" },
        [PH_SAGE]       = { "TYPE A NAME OR SPACE: PICK   ENTER: SAVE", "X: PICK   A: SAVE   B: BACK   LB: NEW", "SWORD: PICK   OK: SAVE   NEW: NEW NAME" },
        [PH_SYNC]       = { "UP/DOWN: CHOOSE   ENTER: OK",       "UP/DOWN: CHOOSE   A: OK   B: BACK",  "SWORD: OK   MAGIC: BACK" },
    };
    if (ctx <= PH_NONE || ctx > PH_SYNC || dev < PD_KEYS || dev > PD_TOUCH) return "";
    return H[ctx][dev];
}

int prompt_dialog_ctx(int restore_state, int speed_state)
{
    switch (restore_state) {
    case RS_CONFIRM: return PH_YESNO;
    case RS_PICK: return PH_PICK;
    case RS_NOTFOUND: return PH_NOTFOUND;
    default: break;
    }
    if (speed_state == SP_DIGIT) return PH_SPEED;
    if (speed_state == SP_ANY) return PH_SPEED_DONE;
    return PH_NONE;
}
