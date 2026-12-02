/* test_prompt.c -- Modern UI's pad / touch answers to the keyboard prompts (#152 step 2,
 * prompt.h): the F7 Y/N and slot picker driven through restore.c over a folder of .usr
 * files, the F9 digit picker through speed.c, the sage's default name and the bytes that
 * type it, and the on-screen hints.  Pure C, no game files. */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "prompt.h"

static int checks, failures;
static void ck(int ok, const char *fmt, ...)
{
    va_list ap; checks++;
    if (ok) return;
    failures++;
    printf("  FAIL ");
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    printf("\n");
}

static Shell sh;
static char dir[64];

static void put_usr(const char *name)
{
    char p[160];
    snprintf(p, sizeof p, "%s/%s.usr", dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    uint8_t b[256] = { 0 };
    b[0xC4] = 0x80;                         /* names a town: restore.c's loadable() */
    fwrite(b, 1, sizeof b, f);
    fclose(f);
}

/* the host's loop: one input through prompt_restore_keys into restore_key */
static void feed(Restore *r, int pin)
{
    int k[2], n = prompt_restore_keys(r->state, pin, k), was = r->state;
    for (int i = 0; i < n; i++) restore_key(r, &sh, k[i], 0);
    if (was == RS_CONFIRM && r->state == RS_PICK) prompt_restore_highlight(r);   /* as main.c does */
}
static int name_is(const Restore *r, const char *s)
{
    size_t n = strlen(s);
    return n <= 8 && memcmp(r->name, s, n) == 0 && (n == 8 || r->name[n] == 0x60);
}

static void t_restore_keys(void)
{
    printf("restore keys    ");
    int k[2];
    ck(prompt_restore_keys(RS_CONFIRM, PI_OK, k) == 1 && k[0] == RK_YES, "confirm: OK is Y");
    ck(prompt_restore_keys(RS_CONFIRM, PI_BACK, k) == 1 && k[0] == RK_NO, "confirm: BACK is N");
    ck(prompt_restore_keys(RS_CONFIRM, PI_UP, k) == 0 && prompt_restore_keys(RS_CONFIRM, PI_LEFT, k) == 0, "confirm: the stick is nothing");
    ck(prompt_restore_keys(RS_PICK, PI_UP, k) == 2 && k[0] == RK_UP && k[1] == RK_TAKE, "pick: Up moves, then Space");
    ck(prompt_restore_keys(RS_PICK, PI_DOWN, k) == 2 && k[0] == RK_DOWN && k[1] == RK_TAKE, "pick: Down moves, then Space");
    ck(prompt_restore_keys(RS_PICK, PI_OK, k) == 1 && k[0] == RK_ACCEPT, "pick: OK is Enter");
    ck(prompt_restore_keys(RS_PICK, PI_BACK, k) == 1 && k[0] == RK_CANCEL, "pick: BACK closes");
    ck(prompt_restore_keys(RS_PICK, PI_LEFT, k) == 1 && k[0] == RK_LEFT, "pick: Left is the caret");
    ck(prompt_restore_keys(RS_NOTFOUND, PI_OK, k) == 1 && k[0] == RK_TAKE, "not found: OK is Space");
    ck(prompt_restore_keys(RS_NOTFOUND, PI_BACK, k) == 1 && k[0] == RK_TAKE, "not found: BACK is Space too");
    ck(prompt_restore_keys(RS_CLOSED, PI_OK, k) == 0, "closed: nothing");
    ck(prompt_restore_keys(RS_PICK, PI_NONE, k) == 0, "no input: nothing");
}

static void t_restore_flow(void)
{
    printf("restore picker  ");
    snprintf(dir, sizeof dir, "/tmp/zel_prompt_%d", (int)getpid());
    char cmd[128];
    snprintf(cmd, sizeof cmd, "mkdir -p %s", dir);
    if (system(cmd) != 0) { ck(0, "mkdir %s", dir); return; }
    put_usr("ALICE"); put_usr("BOB"); put_usr("hero1");
    sh.dir = dir;
    memset(sh.g.player_name, 0, sizeof sh.g.player_name);
    memcpy(sh.g.player_name, "BOB", 3);

    Restore r;
    restore_open(&r);
    ck(r.state == RS_CONFIRM, "F7 opens on Sure?(Y/N)");
    feed(&r, PI_BACK);
    ck(r.state == RS_CLOSED && !r.apply, "BACK is N: the dialog closes, nothing loads");

    restore_open(&r);
    feed(&r, PI_UP); feed(&r, PI_DOWN);
    ck(r.state == RS_CONFIRM, "the stick does not answer Sure?(Y/N)");
    feed(&r, PI_OK);
    ck(r.state == RS_PICK, "OK is Y: the picker");
    ck(r.nfiles == 4 && !strcmp(r.files[0], "Re-Start") && !strcmp(r.files[1], "ALICE") && !strcmp(r.files[3], "HERO1"),
       "rows: Re-Start, then the .usr names upper case, sorted");
    ck(r.sel == 2 && !strcmp(r.files[r.sel], "BOB") && name_is(&r, "BOB"), "the player's own file is highlighted (%d)", r.sel);
    feed(&r, PI_DOWN);
    ck(r.sel == 3 && name_is(&r, "HERO1"), "Down: the next row, its name in the box");
    feed(&r, PI_DOWN);
    ck(r.sel == 3 && name_is(&r, "HERO1"), "Down at the end stays");
    feed(&r, PI_UP); feed(&r, PI_UP);
    ck(r.sel == 1 && name_is(&r, "ALICE"), "Up twice: ALICE");
    feed(&r, PI_OK);
    ck(r.state == RS_CLOSED && r.apply && !strcmp(r.pick, "ALICE"), "OK loads the highlighted file");

    /* a row whose file is gone: Not Found, any button, the picker again */
    restore_open(&r);
    feed(&r, PI_OK);
    snprintf(cmd, sizeof cmd, "%s/ALICE.usr", dir); remove(cmd);
    ck(r.sel == 1 && name_is(&r, "ALICE"), "ALICE (the name the last load took) highlighted");
    feed(&r, PI_OK);
    ck(r.state == RS_NOTFOUND, "a missing file: User File / Not Found");
    feed(&r, PI_BACK);
    ck(r.state == RS_PICK, "BACK clears it: the picker again");
    feed(&r, PI_BACK);
    ck(r.state == RS_CLOSED && !r.apply, "BACK in the picker closes the dialog");

    /* Re-Start through the picker */
    restore_open(&r);
    feed(&r, PI_OK);
    for (int i = 0; i < 6; i++) feed(&r, PI_UP);
    ck(r.sel == 0 && r.restart, "Up to the top: Re-Start in the box");
    feed(&r, PI_OK);
    ck(r.state == RS_CLOSED && r.apply && r.pick[0] == 0, "OK on Re-Start: a new game");

    /* no player name: Re-Start, nothing to highlight */
    memset(sh.g.player_name, 0, sizeof sh.g.player_name);
    restore_open(&r);
    feed(&r, PI_OK);
    ck(r.sel == 0 && r.restart, "no name: Re-Start highlighted, as the original");
    /* a name with no file: left alone, the box keeps it */
    memcpy(sh.g.player_name, "ZED", 3);
    restore_open(&r);
    feed(&r, PI_OK);
    ck(r.sel == 0 && name_is(&r, "ZED"), "a name with no file: the box keeps it, no row moves");
    restore_key(&r, &sh, RK_CANCEL, 0);

    /* a long list: the highlight scrolls the window */
    for (int i = 0; i < 9; i++) { char n[8]; snprintf(n, sizeof n, "S%d", i); put_usr(n); }
    memset(sh.g.player_name, 0, sizeof sh.g.player_name);
    memcpy(sh.g.player_name, "S8", 2);
    restore_open(&r);
    feed(&r, PI_OK);
    ck(!strcmp(r.files[r.sel], "S8") && r.sel >= r.top && r.sel < r.top + 5, "a far row is scrolled into view (sel %d top %d)", r.sel, r.top);
    restore_key(&r, &sh, RK_CANCEL, 0);

    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd) != 0) ck(0, "rm %s", dir);
}

static void t_speed(void)
{
    printf("speed           ");
    SpeedDlg s;
    int d;
    speed_open(&s, 4);
    ck(s.state == SP_DIGIT && s.pick == 6 && !s.modern, "open: the current digit on offer, modern off until the host says");
    ck(prompt_speed_key(&s, PI_UP, &d) == SPK_NONE && s.pick == 7, "Up: one faster");
    ck(prompt_speed_key(&s, PI_RIGHT, &d) == SPK_NONE && s.pick == 8, "Right: one faster");
    prompt_speed_key(&s, PI_UP, &d); prompt_speed_key(&s, PI_UP, &d);
    ck(s.pick == 9, "9 is the top");
    for (int i = 0; i < 12; i++) prompt_speed_key(&s, PI_DOWN, &d);
    ck(s.pick == 0, "0 is the bottom");
    prompt_speed_key(&s, PI_UP, &d); prompt_speed_key(&s, PI_UP, &d); prompt_speed_key(&s, PI_LEFT, &d);
    ck(s.pick == 1, "Left: one slower");
    int k = prompt_speed_key(&s, PI_OK, &d);
    ck(k == SPK_DIGIT && d == 1, "OK types the digit");
    ck(speed_key(&s, k, d) == 9 && s.state == SP_ANY && s.digit == 1, "...which speed.c takes as the key 1: FF33 9");
    ck(prompt_speed_key(&s, PI_DOWN, &d) == SPK_ANY, "then any input closes the box");
    ck(speed_key(&s, SPK_ANY, -1) == 0 && s.state == SP_CLOSED, "...as any key does");
    speed_open(&s, 5);
    ck(prompt_speed_key(&s, PI_BACK, &d) == SPK_CANCEL, "BACK cancels");
    ck(speed_key(&s, SPK_CANCEL, -1) == 0 && s.state == SP_CLOSED, "...the speed unchanged");
    speed_open(&s, 5);
    ck(prompt_speed_key(&s, PI_NONE, &d) == SPK_NONE && s.pick == 5, "no input: nothing");
}

static void t_names(void)
{
    printf("sage names      ");
    char files[4][9] = { "BOB", "HERO1", "HERO2", "HERO4" }, out[9];
    prompt_default_name(&files[0][0], 9, 0, out);
    ck(!strcmp(out, "HERO1"), "no files: HERO1");
    prompt_default_name(&files[0][0], 9, 4, out);
    ck(!strcmp(out, "HERO3"), "the first free one: HERO3 (%s)", out);
    char all[9][9];
    for (int i = 0; i < 9; i++) snprintf(all[i], 9, "HERO%d", i + 1);
    prompt_default_name(&all[0][0], 9, 9, out);
    ck(!strcmp(out, "HERO1"), "all nine taken: HERO1");

    uint8_t q[24];
    int n = prompt_name_keys("HERO3", 0, q, sizeof q);
    ck(n == 5 && !memcmp(q, "HERO3", 5), "into an empty box: just the characters");
    n = prompt_name_keys("HERO3", 1, q, sizeof q);
    ck(n == 13 && q[0] == 0x08 && q[7] == 0x08 && !memcmp(q + 8, "HERO3", 5), "clear first: eight Backspaces, then the name");
    n = prompt_name_keys("ab-1", 0, q, sizeof q);
    ck(n == 3 && !memcmp(q, "AB1", 3), "only what FF29 holds: upper case, digits");
    n = prompt_name_keys("HERO3", 1, q, 4);
    ck(n == 4, "never past max");
}

/* the bytes, replayed into the sage's box as kenjpro does (A642..A653 / A827) */
static void t_box(void)
{
    printf("sage box        ");
    const char *starts[] = { "", "BOB", "ABCDEFGH", "Q" };
    for (int s = 0; s < 4; s++) {
        uint8_t nm[9]; int cur = 0, len = 0;
        memset(nm, 0x60, 8); nm[8] = 0xFF;
        for (int i = 0; starts[s][i]; i++) { nm[i] = (uint8_t)starts[s][i]; cur++; }
        len = cur;
        if (cur >= 8) cur = 7;                    /* A7C4 */
        uint8_t q[24];
        int n = prompt_name_keys("HERO2", 1, q, sizeof q);
        for (int i = 0; i < n; i++) {
            if (q[i] == 0x08) {
                int b = cur ? cur : 1;
                memmove(nm + b - 1, nm + b, (size_t)(8 - b));
                if (len) len--;
                nm[7] = 0x60;
                cur = cur - 1 < 0 ? 0 : cur - 1;
                if (cur > len) cur = len;
            } else {
                if (nm[cur] == 0x60) len++;
                nm[cur] = q[i];
                int c = cur + 1; if (c >= 8) c--; if (c >= len) c = len;
                cur = c;
            }
        }
        ck(len == 5 && !memcmp(nm, "HERO2```", 8), "box \"%s\" -> HERO2 (%.8s, len %d)", starts[s], (const char *)nm, len);
    }
}

static void t_hints(void)
{
    printf("hints           ");
    ck(!strcmp(prompt_hint(PH_YESNO, PD_TOUCH), "SWORD: YES   MAGIC: NO"), "Y/N by touch");
    ck(!strcmp(prompt_hint(PH_YESNO, PD_PAD), "A: YES   B: NO"), "Y/N by pad");
    ck(!strcmp(prompt_hint(PH_YESNO, PD_KEYS), "ENTER: YES   ESC: NO"), "Y/N by keyboard");
    ck(*prompt_hint(PH_NONE, PD_PAD) == 0 && *prompt_hint(99, PD_PAD) == 0 && *prompt_hint(PH_PICK, 7) == 0, "out of range: empty");
    int bad = 0;
    for (int c = PH_YESNO; c <= PH_SYNC; c++)
        for (int d = PD_KEYS; d <= PD_TOUCH; d++) {
            const char *h = prompt_hint(c, d);
            if (!*h || strlen(h) > 44) bad++;
            for (; *h; h++) if (!((*h >= 'A' && *h <= 'Z') || (*h >= '0' && *h <= '9') || strchr(" -/:", *h))) bad++;
        }
    ck(!bad, "every hint is set, fits 44 columns and the OSD font has its glyphs");
    ck(prompt_dialog_ctx(RS_CONFIRM, 0) == PH_YESNO && prompt_dialog_ctx(RS_PICK, 0) == PH_PICK &&
       prompt_dialog_ctx(RS_NOTFOUND, 0) == PH_NOTFOUND, "F7's states");
    ck(prompt_dialog_ctx(0, SP_DIGIT) == PH_SPEED && prompt_dialog_ctx(0, SP_ANY) == PH_SPEED_DONE &&
       prompt_dialog_ctx(0, 0) == PH_NONE, "F9's states, and none");
}

int main(void)
{
    t_restore_keys(); printf("ok\n");
    t_restore_flow(); printf("ok\n");
    t_speed();        printf("ok\n");
    t_names();        printf("ok\n");
    t_box();          printf("ok\n");
    t_hints();        printf("ok\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
