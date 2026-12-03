/* test_config.c — the settings file (#42): the ini parser, the writer, the
 * atomic save and the no-SDL default path.  Needs nothing but the port, so it
 * is part of `make test`'s ten-binaries-and-one contract. */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "config.h"
#include "autoatk.h"
#include "physics.h"
#include "menu.h"
#include "menufont.h"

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

/* ------------------------------------------------------------- the sentinels */
static void t_defaults(void)
{
    printf("defaults        ");
    Config c; config_init(&c);
    ck(c.scale == -1 && c.fullscreen == -1 && c.music == -1 && c.sfx == -1 &&
       c.speaker == -1 && c.volume == -1, "init sets every int sentinel");
    ck(c.dir[0] == 0 && c.video[0] == 0 && c.filter[0] == 0 && c.aspect[0] == 0,
       "init leaves the strings empty");
}

/* ---------------------------------------------------------------- the parse */
static void t_parse(void)
{
    printf("parse           ");
    Config c; config_init(&c);
    int n = config_parse(&c,
        "dir=/games/zeliard\nscale=4\nfullscreen=1\nvideo=ega\nfilter=integer\n"
        "aspect=1:1\nmusic=0\nsfx=1\nspeaker=1\naudio=tandy\nvolume=7\nzoom=on\nsmooth=1\nwide=1\n");
    ck(n == 14, "all fourteen keys recognised (got %d)", n);
    ck(c.zoom == 1, "zoom");
    ck(c.smooth == 1, "smooth");
    ck(c.wide == 1, "wide");
    ck(!strcmp(c.audio, "tandy"), "audio back end");
    ck(!strcmp(c.dir, "/games/zeliard"), "dir");
    ck(c.scale == 4, "scale");
    ck(c.fullscreen == 1, "fullscreen");
    ck(!strcmp(c.video, "ega"), "video");
    ck(!strcmp(c.filter, "integer"), "filter");
    ck(!strcmp(c.aspect, "1:1"), "aspect");
    ck(c.music == 0 && c.sfx == 1 && c.speaker == 1, "music/sfx/speaker");
    ck(c.volume == 7, "volume");
    /* zoom is a level (#126): 0 off / normal, 1 cropped, 2 and 3 the wide view's zoom-out levels; on / off still parse */
    for (int l = 0; l <= 3; l++) {
        char line[16]; snprintf(line, sizeof line, "zoom=%d\n", l);
        Config z; config_init(&z); config_parse(&z, line);
        ck(z.zoom == l, "zoom=%d is level %d", l, l);
    }
    { Config z; config_init(&z); config_parse(&z, "zoom=4\n"); ck(z.zoom == -1, "zoom=4 is not a level"); }
    { Config z; config_init(&z); config_parse(&z, "zoom=off\n"); ck(z.zoom == 0, "zoom=off is 0"); }
    { Config z; config_init(&z); config_parse(&z, "zoom=3\n"); char out[256]; config_render(&z, out, sizeof out); ck(strstr(out, "zoom=3\n") != NULL, "the level is written back as zoom=3"); }
    /* smooth is a mode (#138, #161): 0 off, 1 camera, 2 full, 3 soft, 4 hybrid; the old 0 / 1 and on / off keep their meaning */
    for (int l = 0; l <= 4; l++) {
        char line[16]; snprintf(line, sizeof line, "smooth=%d\n", l);
        Config z; config_init(&z); config_parse(&z, line);
        ck(z.smooth == l, "smooth=%d is mode %d", l, l);
    }
    { Config z; config_init(&z); config_parse(&z, "smooth=on\n"); ck(z.smooth == 1, "smooth=on is camera (1)"); }
    { Config z; config_init(&z); config_parse(&z, "smooth=off\n"); ck(z.smooth == 0, "smooth=off is 0"); }
    { Config z; config_init(&z); config_parse(&z, "smooth=5\n"); ck(z.smooth == -1, "smooth=5 is not a mode"); }
    { Config z; config_init(&z); config_parse(&z, "smooth=4\n"); char out[256]; config_render(&z, out, sizeof out); ck(strstr(out, "smooth=4\n") != NULL, "hybrid is written back as smooth=4"); }
    { Config z; config_init(&z); config_parse(&z, "smooth=2\n"); char out[256]; config_render(&z, out, sizeof out); ck(strstr(out, "smooth=2\n") != NULL, "the mode is written back as smooth=2"); }
}

/* ------------------------------------------------------- missing keys, junk */
static void t_bad(void)
{
    printf("bad lines       ");
    Config c; config_init(&c);
    int n = config_parse(&c,
        "garbage line\n=5\nkeyonly\n\n# comment\n; also a comment\n"
        "scale = 9\nunknown=1\nfullscreen = maybe\n");
    ck(n == 1, "only the one good line is recognised (got %d)", n);
    ck(c.scale == 9, "whitespace around key and value is trimmed");
    ck(c.fullscreen == -1, "a bad boolean leaves the field unset");
    ck(c.dir[0] == 0 && c.video[0] == 0, "junk never touches the other fields");

    Config d; config_init(&d);
    config_parse(&d, "dir=/a b/c  \r\nscale=2\r\n");
    ck(!strcmp(d.dir, "/a b/c"), "a path with spaces survives, trailing CR/space trimmed");
    ck(d.scale == 2, "CRLF line endings");
}

static void t_bools(void)
{
    printf("bool spellings  ");
    Config e; config_init(&e);
    config_parse(&e, "music=on\nsfx=off\nspeaker=true\nfullscreen=no\n");
    ck(e.music == 1 && e.sfx == 0 && e.speaker == 1 && e.fullscreen == 0,
       "on/off/true/no are all understood");
}

/* -------------------------------------------------------------- round trip */
static void t_roundtrip(void)
{
    printf("round trip      ");
    Config a; config_init(&a);
    snprintf(a.dir, sizeof a.dir, "/opt/Zeliard Files");
    a.scale = 5; a.fullscreen = 1; a.zoom = 1; a.smooth = 1; a.wide = 1;
    snprintf(a.video, sizeof a.video, "hgc");
    snprintf(a.filter, sizeof a.filter, "smooth");
    snprintf(a.aspect, sizeof a.aspect, "4:3");
    a.music = 0; a.sfx = 1; a.speaker = 1; a.volume = 3;
    snprintf(a.audio, sizeof a.audio, "tandy");

    char text[4096];
    config_render(&a, text, sizeof text);
    ck(strstr(text, "dir=/opt/Zeliard Files") != NULL, "the writer emits the dir");

    Config b; config_init(&b);
    int n = config_parse(&b, text);
    ck(n == 14, "every rendered key parses back (got %d)", n);
    ck(!strcmp(a.dir, b.dir) && a.scale == b.scale && a.fullscreen == b.fullscreen && a.zoom == b.zoom && a.smooth == b.smooth && a.wide == b.wide &&
       !strcmp(a.video, b.video) && !strcmp(a.filter, b.filter) && !strcmp(a.aspect, b.aspect) &&
       a.music == b.music && a.sfx == b.sfx && a.speaker == b.speaker && a.volume == b.volume &&
       !strcmp(a.audio, b.audio),
       "the round trip is lossless");
}

/* --------------------------------------------------------- the atomic write */
static void t_save(void)
{
    printf("atomic save     ");
    char tmpl[] = "/tmp/zel_cfg_XXXXXX";
    char *base = mkdtemp(tmpl);
    ck(base != NULL, "mkdtemp");
    if (!base) return;

    Config c; config_init(&c);
    snprintf(c.path, sizeof c.path, "%s/sub/zeliard.ini", base);
    c.scale = 2; c.fullscreen = 0;
    snprintf(c.filter, sizeof c.filter, "smooth");
    ck(config_save(&c) == 0, "config_save creates the parent directory and writes");

    FILE *f = fopen(c.path, "rb");
    ck(f != NULL, "the ini exists");
    if (f) fclose(f);

    char tmp[CONFIG_PATH_MAX + 8];
    snprintf(tmp, sizeof tmp, "%s.tmp", c.path);
    ck(access(tmp, F_OK) != 0, "no .tmp file is left behind");

    Config d; config_load(&d, c.path);
    ck(d.scale == 2 && d.fullscreen == 0 && !strcmp(d.filter, "smooth"),
       "the written file loads back");

    Config m; int rc = config_load(&m, "/tmp/zel_cfg_definitely_missing.ini");
    ck(rc == 0 && m.scale == -1 && m.dir[0] == 0, "a missing file is not an error");

    remove(c.path);
    char sub[CONFIG_PATH_MAX + 8];
    snprintf(sub, sizeof sub, "%s/sub", base);
    rmdir(sub);
    rmdir(base);
}

/* ----------------------------------------------------------- the path choice */
static void t_paths(void)
{
    printf("default path    ");
    char out[CONFIG_PATH_MAX];
    setenv("XDG_CONFIG_HOME", "/tmp/xdgtest", 1);
    config_default_path(out, sizeof out, "/usr/bin/zeliard");
    ck(!strcmp(out, "/tmp/xdgtest/zeliard/zeliard.ini"), "XDG_CONFIG_HOME wins");
    unsetenv("XDG_CONFIG_HOME");

    setenv("HOME", "/home/tester", 1);
    config_default_path(out, sizeof out, "/usr/bin/zeliard");
    ck(!strcmp(out, "/home/tester/.config/zeliard/zeliard.ini"), "HOME/.config is the fallback");
    unsetenv("HOME");

    config_default_path(out, sizeof out, "/opt/zel/zeliard");
    ck(!strcmp(out, "/opt/zel/zeliard.ini"), "next to the binary when there is no home");
}

/* ----------------------------------------------- key.* / pad.* (step 2) */
static void t_binds(void)
{
    printf("bindings        ");
    Config c; config_init(&c);
    ck(c.n_key == 0 && c.n_pad == 0, "init: no bindings");
    int n = config_parse(&c,
        "key.sword = Left Ctrl, X\npad.magic=A\nkey.left=Left,A\n"
        "key.sword = Z\nkey.nosuchaction = Q\nkey.up =\nkey.quicksave=Ctrl+Period\n");
    ck(n == 6, "six binding lines kept, the empty value refused (got %d)", n);
    ck(c.n_key == 4 && c.n_pad == 1, "counts (key %d, pad %d)", c.n_key, c.n_pad);
    ck(!strcmp(c.key[0].action, "sword") && !strcmp(c.key[0].value, "Z"),
       "a repeated action replaces its value in place; the last line wins");
    ck(!strcmp(c.key[1].action, "left") && !strcmp(c.key[1].value, "Left,A"), "order and value text kept verbatim");
    ck(!strcmp(c.key[3].value, "Ctrl+Period"), "modifier spelling kept");
    ck(!strcmp(c.pad[0].action, "magic") && !strcmp(c.pad[0].value, "A"), "pad binding");
    ck(config_set(&c, "key.", "X") == 0, "an empty action name is refused");

    char text[4096];
    config_render(&c, text, sizeof text);
    ck(strstr(text, "key.sword=Z\n") && strstr(text, "pad.magic=A\n") && strstr(text, "key.quicksave=Ctrl+Period\n"),
       "render writes the binding lines");
    Config d; config_init(&d); config_parse(&d, text);
    int same = d.n_key == c.n_key && d.n_pad == c.n_pad;
    for (int i = 0; same && i < c.n_key; i++)
        same = !strcmp(d.key[i].action, c.key[i].action) && !strcmp(d.key[i].value, c.key[i].value);
    for (int i = 0; same && i < c.n_pad; i++)
        same = !strcmp(d.pad[i].action, c.pad[i].action) && !strcmp(d.pad[i].value, c.pad[i].value);
    ck(same, "bindings survive render then parse");

    /* saved to disk and loaded back, alongside the ordinary keys */
    char tmpl[] = "/tmp/zel_cfgb_XXXXXX";
    char *base = mkdtemp(tmpl);
    ck(base != NULL, "mkdtemp");
    if (!base) return;
    snprintf(c.path, sizeof c.path, "%s/zeliard.ini", base);
    c.scale = 3;
    ck(config_save(&c) == 0, "save with bindings");
    Config e; config_load(&e, c.path);
    ck(e.scale == 3 && e.n_key == 4 && e.n_pad == 1 && !strcmp(e.key[0].value, "Z"), "bindings load back from the file");
    remove(c.path); rmdir(base);

    /* a full table does not overflow */
    Config f; config_init(&f);
    int ok = 1;
    for (int i = 0; i < CONFIG_MAX_BIND; i++) { char k[32]; snprintf(k, sizeof k, "key.a%d", i); ok &= config_set(&f, k, "X"); }
    ck(ok && f.n_key == CONFIG_MAX_BIND, "the table fills");
    ck(config_set(&f, "key.overflow", "X") == 0 && f.n_key == CONFIG_MAX_BIND, "a full table refuses more");
}

/* The attack shortcut keys' pulse machine (autoatk.h).  The game reads the sword
 * as an edge (set_buttons latches a 0->1 transition), so a pulse must go low
 * between presses; these count the fresh presses the engine would see. */
static int edges(const uint8_t *seq, int n)
{
    int e = 0, prev = 0;
    for (int i = 0; i < n; i++) { int b = seq[i] & 1; if (b && !prev) e++; prev = b; }
    return e;
}

static void t_autoatk(void)
{
    AutoAtk s; autoatk_reset(&s);
    uint8_t d, b, seq[40];

    d = 0; b = 0; autoatk_step(&s, 0, 0, &d, &b);
    ck(d == 0 && b == 0, "nothing held: inputs untouched");

    for (int i = 0; i < 40; i++) { d = 0; b = 0; autoatk_step(&s, 0, 1, &d, &b); seq[i] = b; }
    ck(seq[0] == 1 && seq[1] == 0 && seq[2] == 1 && seq[3] == 0, "auto-fire: press on the first frame, released on the next");
    ck(edges(seq, 40) == 40 / AUTOATK_PERIOD, "auto-fire: %d fresh presses in 40 frames", edges(seq, 40));

    for (int i = 0; i < 12; i++) { d = DIR_LEFT; b = 0; autoatk_step(&s, 0, 1, &d, &b); }
    ck(d == DIR_LEFT, "auto-fire does not touch the direction");

    for (int i = 0; i < 20; i++) { d = DIR_DOWN; b = 0; autoatk_step(&s, 0, 1, &d, &b); seq[i] = b; }
    ck(edges(seq, 20) == 1 && seq[0] == 1 && seq[1] == 1 && seq[19] == 1, "Down+auto-fire: the sword is held, not pulsed (piercing thrust)");

    for (int i = 0; i < 40; i++) { d = DIR_RIGHT; b = 0; autoatk_step(&s, 1, 0, &d, &b); seq[i] = b; }
    ck(d == (DIR_RIGHT | DIR_UP | DIR_DOWN), "combo: Up and Down held, Left/Right still steer");
    ck(edges(seq, 40) == 40 / AUTOATK_PERIOD, "combo: %d fresh presses in 40 frames", edges(seq, 40));

    for (int i = 0; i < 20; i++) { d = DIR_DOWN; b = 0; autoatk_step(&s, 1, 1, &d, &b); seq[i] = b; }
    ck(edges(seq, 20) == 20 / AUTOATK_PERIOD, "combo wins over auto-fire and keeps pulsing with Down held");

    autoatk_step(&s, 0, 0, &d, &b);                  /* released */
    d = 0; b = 0; autoatk_step(&s, 0, 1, &d, &b);
    ck(b == 1, "a new hold starts on a press again (phase reset on release)");
    autoatk_step(&s, 0, 1, &d, &b);                  /* now a low frame */
    autoatk_reset(&s);
    d = 0; b = 0; autoatk_step(&s, 0, 1, &d, &b);
    ck(b == 1, "autoatk_reset restarts the pulse high");

    d = 0; b = 1; autoatk_step(&s, 0, 0, &d, &b);
    ck(b == 1, "the player's own held sword is left alone");
    d = 0; b = 1; autoatk_step(&s, 0, 1, &d, &b); d = 0; b = 1; autoatk_step(&s, 0, 1, &d, &b);
    ck(b == 1, "...also with auto-fire on (level OR pulse)");
}


/* #154: where JUMP goes (ctl_jump) */
static void t_ctl_jump(void)
{
    printf("modern controls ");
    uint8_t d, b; int j;
    d = DIR_LEFT; b = 0; j = ctl_jump(0, 0, 0, 1, &d, &b);
    ck(j == 0 && d == (DIR_LEFT | DIR_UP) && b == 0, "classic: the JUMP button is the original's Up");
    d = 0; b = 0; j = ctl_jump(0, 1, 0, 1, &d, &b);
    ck(j == 0 && d == DIR_UP && b == 0, "classic, town: Up too (a door)");
    d = DIR_RIGHT; b = 2; j = ctl_jump(1, 0, 0, 1, &d, &b);
    ck(j == 1 && d == DIR_RIGHT && b == 2, "modern, cavern: the engine's jump input, the directions untouched");
    d = DIR_UP; b = 0; j = ctl_jump(1, 0, 0, 0, &d, &b);
    ck(j == 0 && d == DIR_UP && b == 0, "modern: the stick's Up still goes to the engine as Up (doors, ladders)");
    d = 0; b = 0; j = ctl_jump(1, 1, 0, 1, &d, &b);
    ck(j == 0 && d == 0 && b == 1, "modern, town: JUMP is OK (the sword bit), never a door");
    d = 0; b = 0; j = ctl_jump(1, 1, 1, 1, &d, &b);
    ck(j == 0 && d == 0 && b == 0, "modern, the sage's name box: nothing (A is Enter there)");
    d = 0; b = 0; j = ctl_jump(1, 0, 0, 0, &d, &b);
    ck(j == 0 && d == 0 && b == 0, "no JUMP: nothing");
    /* the SWIPE button is the combo pulse: Up+Down held, the sword pulsing (autoatk) */
    AutoAtk s; autoatk_reset(&s);
    d = 0; b = 0; autoatk_step(&s, 1, 0, &d, &b);
    ck(d == (DIR_UP | DIR_DOWN) && b == 1, "SWIPE: Up+Down and a sword press on its first frame");
    /* #158: SWIPE in the air (Modern controls) is Down + the sword held, every frame, no pulse */
    int all = 1;
    autoatk_reset(&s);
    for (int i = 0; i < 12; i++) {
        d = DIR_LEFT | DIR_UP; b = 0;
        int c = swipe_air(1, 1, 1, &d, &b);
        autoatk_step(&s, c, 0, &d, &b);
        if (c || d != (DIR_LEFT | DIR_DOWN) || b != 1) all = 0;
    }
    ck(all, "modern, airborne: SWIPE is Down + sword held on every frame, Left still steers, Up dropped");
    d = DIR_RIGHT; b = 0;
    ck(swipe_air(1, 0, 1, &d, &b) == 1 && d == DIR_RIGHT && b == 0, "modern, on the ground: SWIPE stays the combo");
    d = 0; b = 0;
    ck(swipe_air(0, 1, 1, &d, &b) == 1 && d == 0 && b == 0, "classic (Modern controls off): SWIPE in the air is still the combo");
    d = 0; b = 0;
    ck(swipe_air(1, 1, 0, &d, &b) == 0 && d == 0 && b == 0, "no SWIPE: nothing");
    {
        static Game hg; memset(&hg, 0, sizeof hg);
        ck(!hero_airborne(&hg), "airborne: not on the ground");
        hg.vstate = V_RISE; ck(hero_airborne(&hg), "airborne: rising");
        hg.vstate = V_FALL; ck(hero_airborne(&hg), "airborne: falling");
        hg.on_ladder = 0xFF; ck(!hero_airborne(&hg), "airborne: not on a ladder");
        hg.on_ladder = 0; hg.conveyor = 1; ck(!hero_airborne(&hg), "airborne: not on a conveyor (the thrust's own test)");
    }
}

/* ------------------------------------------------------- the in-game menu (#139) */
/* A fake front end: a few settings as plain ints, an action log. */
static struct { int filter, zoom, wide, split, feather, fast, modern, mctl, strip, restored, music, speed, tsize, theight, haptics, quit, saved, load_slot, map_ok, acts, qsaved, tpills, smooth, lock, mapped; char last[32]; } fh;
static int fh_get(void *c, int id, int arg)
{
    (void)c; (void)arg;
    switch (id) {
    case MI_FILTER: return fh.filter; case MI_ZOOM: return fh.zoom; case MI_WIDE: return fh.wide; case MI_SPLIT: return fh.split; case MI_FIX_FEATHER: return fh.feather; case MI_FAST_TALK: return fh.fast;
    case MI_MODERN_UI: return fh.modern; case MI_MODERN_CTL: return fh.mctl; case MI_SPEED_STRIP: return fh.strip;
    case MI_SMOOTH: return fh.smooth; case MI_SMOOTH_LOCK: return fh.lock;
    case MI_SAVE_SLOT: return arg == -1 && fh.qsaved;     /* #163: a quick save over a quick save overwrites */
    case MI_MUSIC: return fh.music; case MI_SPEED: return fh.speed; case MI_TOUCH_SIZE: return fh.tsize; case MI_TOUCH_HEIGHT: return fh.theight; case MI_TOUCH_PILLS: return fh.tpills; case MI_TOUCH_HAPTICS: return fh.haptics;
    default: return 0;
    }
}
static void fh_set(void *c, int id, int arg, int v)
{
    (void)c; (void)arg;
    switch (id) {
    case MI_FILTER: fh.filter = v; break; case MI_ZOOM: fh.zoom = v; break; case MI_WIDE: fh.wide = v; break; case MI_SPLIT: fh.split = v; break; case MI_FIX_FEATHER: fh.feather = v; break; case MI_FAST_TALK: fh.fast = v; break;
    case MI_MODERN_UI: fh.modern = v; break; case MI_MODERN_CTL: fh.mctl = v; break; case MI_SPEED_STRIP: fh.strip = v; break;
    case MI_SMOOTH: fh.smooth = v; break; case MI_SMOOTH_LOCK: fh.lock = v; break;
    case MI_MUSIC: fh.music = v; break; case MI_SPEED: fh.speed = v; break; case MI_TOUCH_SIZE: fh.tsize = v; break; case MI_TOUCH_HEIGHT: fh.theight = v; break; case MI_TOUCH_PILLS: fh.tpills = v; break; case MI_TOUCH_HAPTICS: fh.haptics = v; break;
    default: break;
    }
}
static int fh_act(void *c, int id, int arg)
{
    (void)c; fh.acts++;
    if (id == MI_QUIT) { fh.quit = 1; return 1; }
    if (id == MI_SAVE_SLOT) { fh.saved = arg; return 1; }
    if (id == MI_LOAD_SLOT) { fh.load_slot = arg; return 1; }
    if (id == MI_RESTORE) { fh.restored = 1; return 1; }
    if (id == MI_MAP) { fh.mapped++; return MENU_ACT_KEEP; }   /* #163: the map keeps the menu's place */
    return 0;
}
static int fh_count(void *c, int id) { (void)c; return id == MI_ZOOM ? (fh.wide ? 4 : 2) : id == MI_FILTER ? 7 : 0; }
static void fh_text(void *c, int id, int arg, int v, char *out, size_t n)
{
    (void)c;
    if (id == MI_LOAD_SLOT || id == MI_SAVE_SLOT) snprintf(out, n, "%s", arg == 3 || (arg == -1 && fh.qsaved) ? "29 Nov 10:00" : "empty");
    else if (id == MI_FILTER) snprintf(out, n, "F%d", v);
}
static int fh_enabled(void *c, int id, int arg) { (void)c; return id == MI_LOAD_SLOT ? arg == 3 || (arg == -1 && fh.qsaved) : id == MI_MAP ? fh.map_ok : 1; }
static int fh_info(void *c, int id, int i, char *l, size_t ln, char *v, size_t vn)
{
    (void)c;
    if (id != MI_KEYS || i >= 3) return 0;
    snprintf(l, ln, "Action %d", i); snprintf(v, vn, "Key %d", i);
    return 1;
}
static const MenuHost FH = { NULL, fh_get, fh_set, fh_act, fh_count, fh_text, fh_enabled, fh_info };

static int row_of(const Menu *m, const char *label)
{
    for (int i = 0; i < m->nrows; i++) if (!strcmp(m->row[i].label, label)) return i;
    return -1;
}
static int goto_row(Menu *m, const char *label)
{
    int i = row_of(m, label);
    if (i >= 0) m->cur[m->depth] = i;
    return i;
}

/* #163: closing remembers the page, the row (its square) and the scroll; actions that leave forget it */
static void t_menu_remember(void)
{
    printf("menu remembers  ");
    memset(&fh, 0, sizeof fh);
    fh.speed = 5; fh.tsize = 100; fh.music = 1;
    Menu m;
    menu_init(&m, MENU_SHOW_DESKTOP);
    menu_open(&m, &FH);
    goto_row(&m, "Display"); menu_nav(&m, &FH, MN_OK);
    int f = goto_row(&m, "Filter");
    ck(menu_nav(&m, &FH, MN_CLOSE) == MR_CLOSE && !m.open && m.parked, "Close (Esc / Back) on a submenu closes the menu, parked");
    menu_open(&m, &FH);
    ck(m.open && !m.parked && m.depth == 1 && menu_page(&m) == MP_DISPLAY && menu_cursor(&m) == f, "...the next open is on that page and row");
    ck(menu_nav(&m, &FH, MN_BACK) == MR_PAGE && menu_page(&m) == MP_MAIN && !strcmp(m.row[menu_cursor(&m)].label, "Display"),
       "...Back still goes up, to the row it came from (the stack is kept)");
    ck(menu_nav(&m, &FH, MN_CLOSE) == MR_CLOSE && !m.open, "Close on the main page closes it");
    menu_open(&m, &FH);
    ck(menu_page(&m) == MP_MAIN && !strcmp(m.row[menu_cursor(&m)].label, "Display"), "...and reopens on the same main-page row");
    ck(menu_nav(&m, &FH, MN_BACK) == MR_CLOSE && !m.open && m.parked, "Back on the main page closes it, remembering too");
    menu_open(&m, &FH);
    ck(!strcmp(m.row[menu_cursor(&m)].label, "Display"), "...on the same row");
    /* the square's focus is part of the place, the arm is not */
    fh.qsaved = 1; menu_refresh(&m, &FH);
    int sv = goto_row(&m, "Save state");
    menu_nav(&m, &FH, MN_RIGHT);
    ck(menu_nav(&m, &FH, MN_OK) == MR_ARMED && menu_armed(&m), "a quick save over a quick save arms first");
    menu_nav(&m, &FH, MN_CLOSE);
    ck(!m.open && !menu_armed(&m), "closing disarms");
    menu_open(&m, &FH);
    ck(menu_cursor(&m) == sv && m.sub && !menu_armed(&m), "...and reopens on the square, not armed");
    ck(menu_nav(&m, &FH, MN_OK) == MR_ARMED && fh.saved == 0, "...so the first Enter there arms again, it does not save");
    menu_nav(&m, &FH, MN_LEFT);
    /* actions that leave the menu forget the place */
    goto_row(&m, "Display"); menu_nav(&m, &FH, MN_OK); menu_nav(&m, &FH, MN_BACK);
    goto_row(&m, "Resume");
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && !m.parked, "Resume closes and forgets");
    goto_row(&m, "Audio");                          /* (a stale cursor: the open must not keep it) */
    menu_open(&m, &FH);
    ck(menu_page(&m) == MP_MAIN && menu_cursor(&m) == 0, "...the next open is on Resume");
    goto_row(&m, "Save state"); menu_nav(&m, &FH, MN_OK);
    ck(menu_activate(&m, &FH, row_of(&m, "Slot 2")) == MR_CLOSE && fh.saved == 2 && !m.parked, "a save from the Save page closes and forgets");
    menu_open(&m, &FH);
    ck(menu_page(&m) == MP_MAIN && menu_cursor(&m) == 0, "...the next open is on Resume");
    goto_row(&m, "Load state"); menu_nav(&m, &FH, MN_OK);
    ck(menu_activate(&m, &FH, row_of(&m, "Slot 3")) == MR_CLOSE && fh.load_slot == 3, "a load closes");
    menu_open(&m, &FH);
    ck(menu_page(&m) == MP_MAIN && menu_cursor(&m) == 0, "...and forgets");
    ck(menu_quick(&m, &FH, row_of(&m, "Load state")) == MR_CLOSE && fh.load_slot == -1, "a quick load closes at once (no guard)");
    menu_open(&m, &FH);
    ck(menu_cursor(&m) == 0, "...and forgets");
    goto_row(&m, "Restore game");
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && fh.restored, "Restore game closes");
    menu_open(&m, &FH);
    ck(menu_cursor(&m) == 0, "...and forgets");
    /* the map keeps it: back from the map, Esc reopens on the Map row */
    fh.map_ok = 1; menu_refresh(&m, &FH);
    int mp = goto_row(&m, "Map");
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && fh.mapped == 1 && !m.open && m.parked, "the map closes the menu, keeping the place (MENU_ACT_KEEP)");
    menu_open(&m, &FH);
    ck(menu_page(&m) == MP_MAIN && menu_cursor(&m) == mp, "...the next open is on the Map row");
    /* the Quit confirm: Back goes up, Close is "No, keep playing" */
    goto_row(&m, "Quit"); menu_nav(&m, &FH, MN_OK);
    ck(menu_nav(&m, &FH, MN_BACK) == MR_PAGE && menu_page(&m) == MP_MAIN && !strcmp(m.row[menu_cursor(&m)].label, "Quit"), "Back on the Quit confirm goes up to Quit");
    menu_nav(&m, &FH, MN_OK);
    ck(menu_nav(&m, &FH, MN_CLOSE) == MR_CLOSE && !m.open && !m.parked && !fh.quit, "Close on the Quit confirm resumes and forgets (never reopen on it)");
    menu_open(&m, &FH);
    ck(menu_page(&m) == MP_MAIN && menu_cursor(&m) == 0, "...the next open is on Resume");
    /* the legend: Close keeps the page and the entry; the L key's open is fresh */
    goto_row(&m, "Legend"); menu_nav(&m, &FH, MN_OK);
    int lg = menu_cursor(&m);
    menu_nav(&m, &FH, MN_DOWN);
    ck(menu_page(&m) == MP_LEGEND && menu_cursor(&m) == lg + 1, "the Legend page, one row down");
    menu_nav(&m, &FH, MN_CLOSE); menu_open(&m, &FH);
    ck(menu_page(&m) == MP_LEGEND && menu_cursor(&m) == lg + 1 && m.depth == 1, "Close in the legend reopens there");
    goto_row(&m, "Back"); menu_nav(&m, &FH, MN_OK);
    goto_row(&m, "Display"); menu_nav(&m, &FH, MN_OK);
    menu_park(&m);
    menu_open_page(&m, &FH, MP_LEGEND);
    ck(m.open && menu_page(&m) == MP_LEGEND && m.depth == 1 && m.page[0] == MP_MAIN, "the L key opens the legend fresh, over a parked Display page");
    menu_nav(&m, &FH, MN_BACK);
    ck(menu_page(&m) == MP_MAIN, "...and its Back goes up to the main page");
    menu_close(&m); menu_open(&m, &FH);
    ck(menu_cursor(&m) == 0 && menu_page(&m) == MP_MAIN, "menu_close forgets");
    /* the rows changed while it was closed: the cursor is clamped into them */
    m.show |= MENU_SHOW_MODERN; menu_refresh(&m, &FH);
    menu_nav(&m, &FH, MN_END);
    int last = menu_cursor(&m);
    menu_nav(&m, &FH, MN_CLOSE);
    m.show &= ~MENU_SHOW_MODERN;                   /* Modern UI off meanwhile: one row fewer */
    menu_open(&m, &FH);
    ck(menu_cursor(&m) == last - 1 && menu_cursor(&m) == m.nrows - 1, "fewer rows on reopen: the cursor clamps to the last");
    /* the scroll is kept (a finger scrolled the page away from the cursor) */
    Menu mm;
    MenuLayout L;
    menu_init(&mm, MENU_SHOW_MOBILE); menu_open(&mm, &FH);
    menu_layout(&L, &mm, 2400, 1080, MENU_LAYOUT_MOBILE, 0);
    menu_scroll(&mm, &L, 3);
    int top = mm.top[0];
    ck(top == 3 && menu_cursor(&mm) == 0, "landscape: scrolled 3 rows, the cursor still on Resume");
    menu_nav(&mm, &FH, MN_CLOSE); menu_open(&mm, &FH);
    menu_layout(&L, &mm, 2400, 1080, MENU_LAYOUT_MOBILE, 1);
    ck(L.top == top && menu_cursor(&mm) == 0, "...reopened with the same scroll (keep_top) and row");
}

/* #163: the quick save's confirm: the first press arms, the second saves; anything else disarms */
static void t_menu_arm(void)
{
    printf("quick save arm  ");
    memset(&fh, 0, sizeof fh);
    fh.speed = 5; fh.tsize = 100; fh.music = 1;
    Menu m;
    menu_init(&m, MENU_SHOW_MOBILE);
    menu_open(&m, &FH);
    int sv = row_of(&m, "Save state"), ld = row_of(&m, "Load state");
    ck(m.row[sv].v == 0, "no quick save yet: the save square overwrites nothing (v 0)");
    ck(menu_quick(&m, &FH, sv) == MR_CLOSE && fh.saved == -1 && fh.acts == 1, "...so one tap saves (nothing to lose)");
    fh.qsaved = 1; fh.saved = 0;
    menu_open(&m, &FH);
    ck(m.row[sv].v == 1 && m.row[ld].v == 0, "a quick save exists: the save square overwrites, the load square does not");
    ck(menu_quick(&m, &FH, sv) == MR_ARMED && m.open && fh.saved == 0 && fh.acts == 1, "the first tap only arms");
    ck(menu_armed(&m) && menu_cursor(&m) == sv && m.sub, "...armed, the focus on the square");
    ck(menu_focus_sub(&m, sv, 1) == MR_NONE && menu_armed(&m), "hovering the same square keeps it armed");
    ck(menu_quick(&m, &FH, sv) == MR_CLOSE && fh.saved == -1 && !m.open && !m.parked, "the second tap saves and resumes (the place forgotten)");
    /* things that disarm */
    menu_open(&m, &FH); fh.saved = 0;
    menu_quick(&m, &FH, sv);
    menu_disarm(&m);
    ck(!menu_armed(&m) && menu_quick(&m, &FH, sv) == MR_ARMED && fh.saved == 0, "the timer's disarm: the next tap arms again");
    ck(menu_focus_sub(&m, ld, 0) == MR_MOVED && !menu_armed(&m), "moving the focus to another row disarms");
    menu_quick(&m, &FH, sv);
    ck(menu_quick(&m, &FH, ld) == MR_CLOSE && fh.load_slot == -1 && fh.saved == 0, "armed save, then the load square: it loads (no save)");
    menu_open(&m, &FH);
    menu_quick(&m, &FH, sv);
    ck(menu_activate(&m, &FH, sv) == MR_PAGE && menu_page(&m) == MP_SAVE && !menu_armed(&m), "a tap on the row's main part opens the page, disarmed");
    menu_nav(&m, &FH, MN_BACK);
    /* keys and pad: Right onto the square, Enter / A arms, Enter / A again saves; any other key disarms */
    m.cur[0] = sv; m.sub = 0;
    ck(menu_nav(&m, &FH, MN_RIGHT) == MR_MOVED && m.sub, "Right onto the save square (#160)");
    ck(menu_nav(&m, &FH, MN_OK) == MR_ARMED && menu_armed(&m), "Enter arms");
    ck(menu_nav(&m, &FH, MN_RIGHT) == MR_NONE && !menu_armed(&m) && m.sub, "Right (nowhere to go) still disarms");
    menu_nav(&m, &FH, MN_OK);
    ck(menu_nav(&m, &FH, MN_LEFT) == MR_MOVED && !menu_armed(&m) && !m.sub, "Left back to the row disarms");
    menu_nav(&m, &FH, MN_RIGHT); menu_nav(&m, &FH, MN_OK);
    ck(menu_nav(&m, &FH, MN_DOWN) == MR_MOVED && !menu_armed(&m) && menu_cursor(&m) == ld, "Down disarms");
    menu_nav(&m, &FH, MN_UP); menu_nav(&m, &FH, MN_RIGHT); menu_nav(&m, &FH, MN_OK);
    fh.qsaved = 0; menu_refresh(&m, &FH);
    ck(!menu_armed(&m), "the quick save went away meanwhile: nothing to overwrite, disarmed");
    fh.qsaved = 1; menu_refresh(&m, &FH);
    menu_nav(&m, &FH, MN_OK);
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && fh.saved == -1, "Enter Enter on the square saves");
    /* the load square: never armed */
    fh.load_slot = 0;
    menu_open(&m, &FH); m.cur[0] = ld; m.sub = 0;
    menu_nav(&m, &FH, MN_RIGHT);
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && fh.load_slot == -1, "Enter on the load square loads at once");
    /* the slot rows on the Save page are not guarded (they are a deliberate page away) */
    menu_open(&m, &FH); goto_row(&m, "Save state"); menu_nav(&m, &FH, MN_OK);
    ck(menu_activate(&m, &FH, row_of(&m, "Slot 3")) == MR_CLOSE && fh.saved == 3, "the Save page's slots save on one press");
}

/* #160: Save state / Load state as split rows: the page on the row, the quick save / load on a square */
static void t_menu_split(void)
{
    printf("menu split rows ");
    memset(&fh, 0, sizeof fh);
    for (int lay = 0; lay < 2; lay++) {
        Menu m;
        fh.load_slot = 0; fh.qsaved = 0;
        menu_init(&m, lay ? MENU_SHOW_MOBILE : MENU_SHOW_DESKTOP);
        menu_open(&m, &FH);
        int sv = row_of(&m, "Save state"), ld = row_of(&m, "Load state");
        ck(sv > 0 && ld == sv + 1 && m.row[sv].it->kind == MK_SPLIT && m.row[ld].it->kind == MK_SPLIT, "Save / Load state are split rows, in both layouts");
        ck(m.row[sv].it->id == MI_SAVE_SLOT && m.row[sv].it->arg == -1 && m.row[ld].it->id == MI_LOAD_SLOT && m.row[ld].it->arg == -1,
           "...their squares are the quick slot's save and load");
        ck(!strcmp(m.row[sv].value, "empty") && m.row[sv].quick && !m.row[ld].quick && m.row[ld].enabled,
           "...the quick slot's time shown, the Load square dimmed with no quick save (the row itself is not)");
        /* keys / pad: Enter opens the page, Right goes onto the square, Enter there runs it, Left comes back */
        m.cur[0] = sv - 1; menu_nav(&m, &FH, MN_DOWN);
        ck(menu_cursor(&m) == sv && !m.sub, "Down onto the Save row focuses its main part");
        ck(menu_nav(&m, &FH, MN_RIGHT) == MR_MOVED && m.sub && menu_page(&m) == MP_MAIN, "Right moves the focus onto the square");
        ck(menu_nav(&m, &FH, MN_RIGHT) == MR_NONE && m.sub, "...and no further");
        ck(menu_nav(&m, &FH, MN_LEFT) == MR_MOVED && !m.sub && menu_page(&m) == MP_MAIN, "Left comes back to the row");
        menu_nav(&m, &FH, MN_RIGHT);
        ck(menu_nav(&m, &FH, MN_DOWN) == MR_MOVED && menu_cursor(&m) == ld && !m.sub, "Down leaves the square for the next row's main part");
        ck(menu_nav(&m, &FH, MN_RIGHT) == MR_PAGE && menu_page(&m) == MP_LOAD, "Right on Load with no quick save opens the page (as a submenu)");
        menu_nav(&m, &FH, MN_BACK);
        ck(menu_cursor(&m) == ld && !m.sub, "...Back returns to the row");
        m.cur[0] = sv; menu_refresh(&m, &FH);
        ck(menu_nav(&m, &FH, MN_OK) == MR_PAGE && menu_page(&m) == MP_SAVE, "Enter on the row opens the Save state page");
        menu_nav(&m, &FH, MN_BACK);
        fh.saved = 0; fh.acts = 0;
        menu_nav(&m, &FH, MN_RIGHT);
        ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && fh.saved == -1 && fh.acts == 1 && !m.open, "Enter on the square quick-saves and resumes");
        menu_open(&m, &FH);
        ck(menu_quick(&m, &FH, ld) == MR_NONE && fh.load_slot == 0 && m.open, "a dim Load square does nothing");
        /* the layout: the square at the row's right end, the rest the row */
        MenuLayout L;
        int ww = lay ? 1080 : 1280, wh = lay ? 2400 : 800;
        for (int o = 0; o < 2; o++) {
            int w = o ? wh : ww, h = o ? ww : wh, x, y, rw, rh, qx, qy, qw, qh, part;
            m.cur[0] = sv; m.sub = 0;
            menu_layout(&L, &m, w, h, lay ? MENU_LAYOUT_MOBILE : MENU_LAYOUT_DESKTOP, 0);
            ck(menu_row_rect(&L, sv, &x, &y, &rw, &rh) && menu_quick_rect(&L, sv, &qx, &qy, &qw, &qh), "the Save row and its square are in view");
            ck(qw == rh && qh == rh && qx + qw == x + rw && qy == y && qw * 4 < rw, "...a square at the row's right end, under a quarter of it");
            ck(menu_hit(&L, &m, qx + qw / 2, qy + qh / 2, &part) == sv && part == MH_QUICK, "...the square's middle hits MH_QUICK");
            ck(menu_hit(&L, &m, qx + qw - 1, qy, &part) == sv && part == MH_QUICK, "...its corner too");
            ck(menu_hit(&L, &m, x + rw * 70 / 100, y + rh / 2, &part) == sv && part == MH_ROW, "...70% along the row is still the row");
            ck(menu_hit(&L, &m, qx - L.quick_gap - 1, y + rh / 2, &part) == sv && part == MH_ROW, "...and so is just left of the square");
        }
        /* pointer: hover the square, tap the row */
        ck(menu_focus_sub(&m, sv, 1) == MR_MOVED && m.sub && menu_cursor(&m) == sv, "hovering the square focuses it");
        ck(menu_focus_sub(&m, ld, 1) == MR_MOVED && !m.sub && menu_cursor(&m) == ld, "...not a dim one (the row instead)");
        ck(menu_activate(&m, &FH, sv) == MR_PAGE && menu_page(&m) == MP_SAVE && !m.sub, "a tap on the row opens the page");
        menu_nav(&m, &FH, MN_BACK);
        /* a quick save made: the Load square lights up, shows its time and loads */
        fh.qsaved = 1; menu_refresh(&m, &FH);
        ck(m.row[ld].quick && !strcmp(m.row[ld].value, "29 Nov 10:00") && !strcmp(m.row[sv].value, "29 Nov 10:00"), "with a quick save both rows show its time, Load's square lit");
        m.cur[0] = ld; m.sub = 0;
        ck(menu_nav(&m, &FH, MN_RIGHT) == MR_MOVED && m.sub && menu_page(&m) == MP_MAIN, "...Right on Load now goes onto its square");
        fh.load_slot = 0;
        ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && fh.load_slot == -1 && !m.open, "...Enter there quick-loads and resumes");
        menu_open(&m, &FH); m.cur[0] = ld; m.sub = 1;
        fh.qsaved = 0; menu_refresh(&m, &FH);
        ck(!m.sub, "the focus leaves a square that goes dim");
        menu_open(&m, &FH);
        ck(menu_quick(&m, &FH, ld) == MR_NONE, "...and a tap on it does nothing");
        menu_close(&m);
    }
}

static void t_menu(void)
{
    printf("in-game menu    ");
    memset(&fh, 0, sizeof fh);
    fh.speed = 5; fh.tsize = 100; fh.music = 1;
    Menu m;
    menu_init(&m, MENU_SHOW_DESKTOP);
    menu_open(&m, &FH);
    ck(m.open && menu_page(&m) == MP_MAIN, "opens on the main page");
    ck(menu_cursor(&m) == 0 && !strcmp(m.row[0].label, "Resume"), "the cursor starts on Resume");
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && !m.open, "Enter on Resume closes it (the old Esc-Enter resume)");
    menu_open(&m, &FH);
    ck(menu_nav(&m, &FH, MN_BACK) == MR_CLOSE && !m.open, "Back on the main page closes it (Esc Esc)");
    menu_open(&m, &FH);
    ck(menu_nav(&m, &FH, MN_UP) == MR_NONE && menu_cursor(&m) == 0, "no wrap above the first row");
    ck(menu_nav(&m, &FH, MN_DOWN) == MR_MOVED && menu_cursor(&m) == 1, "Down moves");
    /* the Map row: dimmed out of a cavern, so the cursor skips it */
    int map = row_of(&m, "Map");
    ck(map > 0 && !m.row[map].enabled, "Map is disabled when the host says so");
    m.cur[0] = map - 1; menu_nav(&m, &FH, MN_DOWN);
    ck(menu_cursor(&m) == map + 1, "the cursor skips a disabled row");
    fh.map_ok = 1; menu_refresh(&m, &FH);
    ck(m.row[map].enabled, "...and finds it again once enabled");
    /* Display: a choice wraps both ways, a toggle flips */
    goto_row(&m, "Display");
    ck(menu_nav(&m, &FH, MN_OK) == MR_PAGE && menu_page(&m) == MP_DISPLAY, "Enter on a submenu opens it");
    ck(row_of(&m, "Fullscreen") >= 0, "the desktop gets Fullscreen");
    int f = goto_row(&m, "Filter");
    ck(f >= 0 && menu_cursor(&m) == f, "the Filter row");
    menu_nav(&m, &FH, MN_RIGHT);
    ck(fh.filter == 1 && !strcmp(m.row[f].value, "F1"), "Right steps the choice and the row shows the host's name");
    fh.filter = 0; menu_refresh(&m, &FH); menu_nav(&m, &FH, MN_LEFT);
    ck(fh.filter == 6, "Left from the first value wraps to the last (count from the host)");
    menu_nav(&m, &FH, MN_OK);
    ck(fh.filter == 0, "Enter on a choice steps it forward, wrapping");
    int z = goto_row(&m, "Zoom");
    fh.zoom = 1; menu_refresh(&m, &FH); menu_nav(&m, &FH, MN_RIGHT);
    ck(z >= 0 && fh.zoom == 0, "the zoom choice has 2 values outside the wide view");
    goto_row(&m, "Widescreen"); menu_nav(&m, &FH, MN_OK);
    ck(fh.wide == 1 && m.row[row_of(&m, "Widescreen")].v == 1, "Enter flips a toggle; the row's value follows");
    goto_row(&m, "Zoom"); fh.zoom = 3; menu_refresh(&m, &FH); menu_nav(&m, &FH, MN_RIGHT);
    ck(fh.zoom == 0, "...and 4 in it");
    /* #143, #161: Smooth scrolling (five modes), Lock step to display (a toggle), Split step (off / sprites / wipe) */
    int smr = row_of(&m, "Smooth scrolling"), lkr = row_of(&m, "Lock step to display"), spl = row_of(&m, "Split step");
    ck(smr >= 0 && lkr == smr + 1 && spl == lkr + 1 && m.row[lkr].v == 0 && m.row[spl].v == 0,
       "Display has Smooth scrolling, Lock step to display and Split step rows, in that order, off");
    goto_row(&m, "Smooth scrolling"); fh.smooth = 3; menu_refresh(&m, &FH); menu_nav(&m, &FH, MN_RIGHT);
    ck(fh.smooth == 4, "Smooth scrolling has a fifth mode after Soft (Hybrid, 4)");
    menu_nav(&m, &FH, MN_RIGHT);
    ck(fh.smooth == 0, "...and wraps from it to Off");
    menu_nav(&m, &FH, MN_LEFT);
    ck(fh.smooth == 4, "...and back");
    goto_row(&m, "Lock step to display"); menu_nav(&m, &FH, MN_OK);
    ck(fh.lock == 1 && m.row[lkr].v == 1, "Enter turns the step lock on through the host");
    menu_nav(&m, &FH, MN_OK);
    ck(fh.lock == 0, "...and off again");
    goto_row(&m, "Split step"); menu_nav(&m, &FH, MN_OK);
    ck(fh.split == 1 && m.row[spl].v == 1, "Enter steps the split step to Sprites through the host");
    menu_nav(&m, &FH, MN_OK);
    ck(fh.split == 2 && m.row[spl].v == 2, "...then to Wipe");
    menu_nav(&m, &FH, MN_OK);
    ck(fh.split == 0, "...and off again");
    menu_nav(&m, &FH, MN_LEFT);
    ck(fh.split == 2, "Left from Off is Wipe (three values)");
    fh.split = 0; menu_refresh(&m, &FH);
    ck(menu_nav(&m, &FH, MN_BACK) == MR_PAGE && menu_page(&m) == MP_MAIN, "Back returns to the main page");
    ck(!strcmp(m.row[menu_cursor(&m)].label, "Display"), "...with the cursor where it was");
    /* Game: a slider clamps, steps and snaps */
    goto_row(&m, "Game"); menu_nav(&m, &FH, MN_RIGHT);
    ck(menu_page(&m) == MP_GAME, "Right on a submenu opens it too");
    int sp = goto_row(&m, "Speed");
    menu_nav(&m, &FH, MN_RIGHT);
    ck(fh.speed == 6, "Right steps the slider");
    fh.speed = 9; menu_refresh(&m, &FH); menu_nav(&m, &FH, MN_RIGHT);
    ck(fh.speed == 9, "the slider stops at its top");
    ck(menu_set_value(&m, &FH, sp, 2) == MR_CHANGED && fh.speed == 2, "a drag sets the slider");
    ck(menu_nav(&m, &FH, MN_OK) == MR_NONE && fh.speed == 2, "Enter on a slider does nothing");
    ck(row_of(&m, "Combo attack") >= 0 && !strcmp(m.row[row_of(&m, "Combo attack")].value, "hold A"), "the desktop's attack shortcuts are listed");
    menu_nav(&m, &FH, MN_LEFT);
    ck(fh.speed == 1, "Left on a slider steps it down (not Back)");
    /* #152: the Modern UI toggle, after Speed */
    int mu = row_of(&m, "Modern UI");
    ck(mu == row_of(&m, "Speed") + 1 && m.row[mu].it->kind == MK_TOGGLE, "Game has a Modern UI toggle after Speed");
    menu_activate(&m, &FH, mu);
    ck(fh.modern == 1, "...that sets it through the host");
    /* #154: the Modern controls toggle, right after Modern UI, separate from it */
    int mc = row_of(&m, "Modern controls");
    ck(mc == mu + 1 && m.row[mc].it->kind == MK_TOGGLE && m.row[mc].v == 0, "Game has a Modern controls toggle after Modern UI, off");
    menu_activate(&m, &FH, mc);
    ck(fh.mctl == 1 && fh.modern == 1 && m.row[mc].v == 1, "...that sets it through the host and leaves Modern UI alone");
    menu_activate(&m, &FH, mc);
    ck(fh.mctl == 0 && fh.modern == 1, "...and clears it again");
    menu_nav(&m, &FH, MN_BACK);
    /* #150: the Fixes page (#144), after Game: the Kioku Feather toggle, off, through the host */
    ck(row_of(&m, "Fixes") == row_of(&m, "Game") + 1, "the main page has Fixes right after Game");
    goto_row(&m, "Fixes"); menu_nav(&m, &FH, MN_OK);
    {
        int ff = row_of(&m, "Feather to last sage");
        ck(menu_page(&m) == MP_FIXES && !strcmp(menu_page_title(MP_FIXES), "Fixes") && ff == 0 && m.nrows == 3 && m.row[ff].v == 0,
           "Fixes: the Feather to last sage toggle (off), Fast shops & talk and Back");
        menu_nav(&m, &FH, MN_OK);
        ck(fh.feather == 1 && m.row[ff].v == 1, "Enter turns the feather fix on through the host");
        menu_nav(&m, &FH, MN_OK);
        ck(fh.feather == 0, "...and off again");
        /* #148: Fast shops & talk, the next row, a toggle through the host that leaves the feather alone */
        int ft = row_of(&m, "Fast shops & talk");
        ck(ft == ff + 1 && m.row[ft].v == 0, "Fixes: Fast shops & talk is the second row, off");
        goto_row(&m, "Fast shops & talk"); menu_nav(&m, &FH, MN_OK);
        ck(fh.fast == 1 && m.row[ft].v == 1 && fh.feather == 0, "Enter turns fast shops and talk on through the host");
        menu_nav(&m, &FH, MN_OK);
        ck(fh.fast == 0, "...and off again");
    }
    menu_nav(&m, &FH, MN_BACK);
    ck(row_of(&m, "Speed") < 0, "no Speed row on the main page while Modern UI is off");
    m.show |= MENU_SHOW_MODERN; menu_refresh(&m, &FH);
    ck(row_of(&m, "Speed") == 1 && row_of(&m, "Resume") == 0, "Modern UI: Speed is the main page's second row");
    fh.speed = 6; menu_refresh(&m, &FH); goto_row(&m, "Speed");
    ck(menu_nav(&m, &FH, MN_RIGHT) == MR_CHANGED && fh.speed == 7 && menu_page(&m) == MP_MAIN, "...Right speeds it up, live, on the main page");
    ck(menu_nav(&m, &FH, MN_LEFT) == MR_CHANGED && fh.speed == 6, "...Left slows it");
    m.show &= ~MENU_SHOW_MODERN; menu_refresh(&m, &FH);
    /* Controls: the key reference from the host, no touch rows on the desktop */
    goto_row(&m, "Controls"); menu_nav(&m, &FH, MN_OK);
    ck(m.nrows == 4 && !strcmp(m.row[1].label, "Action 1") && !strcmp(m.row[1].value, "Key 1"), "the desktop's Controls page is the key list (+ Back)");
    ck(row_of(&m, "Size") < 0 && row_of(&m, "Vibrate on press") < 0, "no touch rows on the desktop");
    ck(menu_nav(&m, &FH, MN_END) == MR_MOVED && !strcmp(m.row[menu_cursor(&m)].label, "Back"), "End goes to the last row");
    menu_nav(&m, &FH, MN_HOME);
    ck(menu_cursor(&m) == 0, "Home to the first");
    menu_nav(&m, &FH, MN_BACK);
    /* Load: an empty slot cannot be picked, a used one closes the menu through the host */
    goto_row(&m, "Load state"); menu_nav(&m, &FH, MN_OK);
    ck(!strcmp(m.row[menu_cursor(&m)].label, "Slot 3"), "the Load page opens on the first slot that has a state");
    ck(!strcmp(m.row[3].value, "29 Nov 10:00") && !strcmp(m.row[1].value, "empty"), "the slots show their time or empty");
    ck(menu_activate(&m, &FH, 1) == MR_NONE && fh.load_slot == 0, "an empty slot does nothing");
    ck(menu_activate(&m, &FH, 3) == MR_CLOSE && fh.load_slot == 3 && !m.open, "a used slot loads and resumes");
    /* #154: the original's F7 Restore Game, from the main page: the host's action, and the menu closes */
    menu_open(&m, &FH);
    {
        int rg = row_of(&m, "Restore game");
        ck(rg == row_of(&m, "Load state") + 1 && m.row[rg].enabled, "the main page has Restore game after Load state (desktop)");
        ck(row_of(&m, "Quick save") < 0 && row_of(&m, "Quick load") < 0, "no quick save / load rows on the desktop's main page (the split rows' squares, #160)");
        ck(menu_activate(&m, &FH, rg) == MR_CLOSE && fh.restored == 1 && !m.open, "Restore game asks the host and closes the menu");
    }
    /* Quit: a confirm page whose first row keeps playing */
    menu_open(&m, &FH);
    goto_row(&m, "Quit"); menu_nav(&m, &FH, MN_OK);
    ck(menu_page(&m) == MP_QUIT && !strcmp(m.row[menu_cursor(&m)].label, "No, keep playing"), "Quit asks first, on No");
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && !m.open && !fh.quit, "Enter Enter does not quit: No, keep playing resumes (#163)");
    menu_open(&m, &FH);
    ck(menu_page(&m) == MP_MAIN && menu_cursor(&m) == 0, "...and forgets the place: the next open is on Resume");
    goto_row(&m, "Quit"); menu_nav(&m, &FH, MN_OK); menu_nav(&m, &FH, MN_DOWN);
    ck(menu_nav(&m, &FH, MN_OK) == MR_CLOSE && fh.quit, "Yes quits");
    /* the mobile rows */
    Menu mm;
    menu_init(&mm, MENU_SHOW_MOBILE);
    menu_open(&mm, &FH);
    goto_row(&mm, "Controls"); menu_nav(&mm, &FH, MN_OK);
    ck(row_of(&mm, "Touch controls") == 0 && row_of(&mm, "Size") == 1 && row_of(&mm, "Height") == 2 && row_of(&mm, "Buttons row") == 3 &&
       row_of(&mm, "Opacity") == 4 && row_of(&mm, "Vibrate on press") == 5 && row_of(&mm, "Speed buttons") == 6 && mm.nrows == 8,
       "mobile Controls: mode, size, height (#157), buttons row (#160), opacity, vibrate, speed buttons (#154), Back");
    ck(mm.row[6].v == 0 && menu_activate(&mm, &FH, 6) == MR_CHANGED && fh.strip == 1, "Speed buttons: off, a toggle through the host");
    /* #160: the pill row's place, a two-value choice (Top / Bottom) through the host, Top first */
    {
        int br = goto_row(&mm, "Buttons row");
        ck(mm.row[br].it->kind == MK_CHOICE && mm.row[br].it->id == MI_TOUCH_PILLS && mm.row[br].v == 0, "Buttons row: a choice, Top (0) to start");
        ck(menu_nav(&mm, &FH, MN_RIGHT) == MR_CHANGED && fh.tpills == 1, "...Right makes it Bottom through the host");
        ck(menu_nav(&mm, &FH, MN_RIGHT) == MR_CHANGED && fh.tpills == 0, "...and wraps back to Top");
        ck(menu_nav(&mm, &FH, MN_OK) == MR_CHANGED && fh.tpills == 1, "...Enter steps it too");
        fh.tpills = 0;
    }
    fh.theight = 2; menu_refresh(&mm, &FH); goto_row(&mm, "Height");
    ck(menu_nav(&mm, &FH, MN_RIGHT) == MR_CHANGED && fh.theight == 3, "Height: Right raises it a step, through the host");
    fh.theight = 4; menu_refresh(&mm, &FH);
    ck(menu_nav(&mm, &FH, MN_RIGHT) != MR_CHANGED && fh.theight == 4, "...and stops at Highest (a slider, no wrap)");
    ck(menu_set_value(&mm, &FH, 1, 133) == MR_CHANGED && fh.tsize == 130, "a size drag snaps to the step of 10");
    menu_nav(&mm, &FH, MN_BACK); goto_row(&mm, "Display"); menu_nav(&mm, &FH, MN_OK);
    ck(row_of(&mm, "Fullscreen") < 0, "no Fullscreen row on a phone");
    ck(row_of(&mm, "Orientation") >= 0, "an Orientation row on a phone");
    ck(row_of(&mm, "Split step") >= 0, "the Split step row on a phone too (the gear menu, #143)");
    mm.show |= MENU_SHOW_MODERN; menu_nav(&mm, &FH, MN_BACK);
    ck(row_of(&mm, "Speed") == 1, "Modern UI on a phone: Speed on the main page too");
    /* #154 / #160: quick save and load on the phone's main page, now the squares of the Save / Load state rows */
    {
        int ss = row_of(&mm, "Save state"), ls = row_of(&mm, "Load state");
        ck(row_of(&mm, "Quick save") < 0 && row_of(&mm, "Quick load") < 0 && ls == ss + 1 && row_of(&mm, "Restore game") == ls + 1,
           "phone main page: no Quick save / Quick load rows, Restore game right after Load state");
        fh.saved = 0;
        ck(menu_quick(&mm, &FH, ss) == MR_CLOSE && fh.saved == -1, "the Save state row's square saves to the quick slot and resumes");
        menu_open(&mm, &FH); mm.show |= MENU_SHOW_MODERN; menu_refresh(&mm, &FH);
    }
    mm.show &= ~MENU_SHOW_MODERN; menu_refresh(&mm, &FH); goto_row(&mm, "Display"); menu_nav(&mm, &FH, MN_OK);
    menu_nav(&mm, &FH, MN_BACK); goto_row(&mm, "Controls"); menu_nav(&mm, &FH, MN_OK);
    menu_activate(&mm, &FH, row_of(&mm, "Vibrate on press"));
    ck(fh.haptics == 1, "Vibrate on press is a toggle through the host");

    /* the layouts */
    MenuLayout L;
    menu_open(&m, &FH);
    menu_layout(&L, &m, 1280, 800, MENU_LAYOUT_DESKTOP, 0);
    ck(L.px > 0 && L.px + L.pw < 1280 && L.py > 0 && L.py + L.ph <= 800, "desktop: a centred panel inside the window");
    ck(L.pw < 1280 * 2 / 3 && L.nvis >= m.nrows, "desktop: compact, and the main page fits without scrolling");
    ck(L.scale == 2, "desktop 1280x800: text at 2x");
    int x, y, w, h, part;
    menu_row_rect(&L, 2, &x, &y, &w, &h);
    ck(menu_hit(&L, &m, x + 5, y + h / 2, &part) == 2 && part == MH_ROW, "a click inside row 2 hits it");
    ck(menu_hit(&L, &m, 2, 2, &part) == -1 && part == MH_OUTSIDE, "outside the panel: no row, MH_OUTSIDE (#163: a tap there closes)");
    ck(menu_hit(&L, &m, L.px + L.pw / 2, L.py + 1, &part) == -1 && part != MH_OUTSIDE, "...the panel's title is inside it");
    menu_layout(&L, &mm, 1080, 2400, MENU_LAYOUT_MOBILE, 0);
    ck(L.row_h >= 100 && L.scale >= 3, "mobile portrait: thumb-sized rows, large text");
    ck(L.pw <= 1080 && L.px >= 0 && L.nvis >= mm.nrows, "mobile portrait: the page fits the width and the height");
    menu_init(&mm, MENU_SHOW_MOBILE); menu_open(&mm, &FH);
    menu_layout(&L, &mm, 2400, 1080, MENU_LAYOUT_MOBILE, 0);
    ck(L.pw < 2400 && L.nvis < mm.nrows, "mobile landscape: a capped column that scrolls the main page");
    mm.cur[0] = mm.nrows - 1;
    menu_layout(&L, &mm, 2400, 1080, MENU_LAYOUT_MOBILE, 0);
    ck(L.top > 0 && L.top + L.nvis >= mm.nrows, "the scroll follows the cursor to the last row");
    menu_scroll(&mm, &L, -100);
    ck(mm.top[0] == 0, "scrolling clamps at the top");
    ck(menu_hit(&L, &mm, L.back_x, L.back_y, &part) == -1 && part == MH_TITLE_BACK, "the round back button");
    ck(menu_hit(&L, &mm, L.px - 1, L.py + L.ph / 2, &part) == -1 && part == MH_OUTSIDE, "mobile: left of the column is outside");
    /* a choice row's arrows and a slider's track */
    menu_init(&mm, MENU_SHOW_MOBILE); menu_open(&mm, &FH);
    goto_row(&mm, "Game"); menu_nav(&mm, &FH, MN_OK);
    menu_layout(&L, &mm, 1080, 2400, MENU_LAYOUT_MOBILE, 0);
    int s0 = row_of(&mm, "Speed"), x0, x1, ty;
    menu_row_rect(&L, s0, &x, &y, &w, &h);
    ck(menu_hit(&L, &mm, x + w - 5, y + h / 2, &part) == s0 && part == MH_RIGHT, "the right arrow of a slider");
    menu_track(&L, s0, &x0, &x1, &ty);
    ck(menu_hit(&L, &mm, (x0 + x1) / 2, ty, &part) == s0 && part == MH_TRACK, "the slider's track");
    ck(menu_track_value(&L, mm.row[s0].it, s0, x0) == 0 && menu_track_value(&L, mm.row[s0].it, s0, x1) == 9 &&
       menu_track_value(&L, mm.row[s0].it, s0, x1 + 500) == 9, "the track maps its ends to the range, clamped");
    ck(menu_layout_by_name("mobile") == MENU_LAYOUT_MOBILE && menu_layout_by_name("desktop") == MENU_LAYOUT_DESKTOP &&
       menu_layout_by_name("tv") == -1, "--menu-layout names");
    /* the font: lower case exists, fixed pitch */
    const uint8_t *g = menufont_glyph('g'), *G = menufont_glyph('G'), *q = menufont_glyph('\x01');
    int lit = 0;
    for (int r = 0; r < MENUFONT_H; r++) lit += g[r] != 0;
    ck(lit > 4 && memcmp(g, G, MENUFONT_H) != 0, "the menu font has its own lower case");
    ck(q == menufont_glyph('?') && menufont_text_width("Resume", 2) == 6 * MENUFONT_W * 2, "out-of-range glyphs are '?'; fixed pitch");
    /* the touch mode key */
    Config c; config_init(&c);
    ck(config_set(&c, "touch", "off") == 1 && !strcmp(c.touch, "off") && config_set(&c, "touch", "maybe") == 0, "touch=auto|on|off");
    char buf[4096]; config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "touch=off\n") != NULL, "touch= is written back");
    /* #139 step 2: haptics and orientation */
    ck(c.touch_haptics == -1 && c.orientation[0] == 0, "haptics and orientation start unset");
    ck(config_set(&c, "touch.haptics", "0") == 1 && c.touch_haptics == 0 && config_set(&c, "touch.haptics", "loud") == 0, "touch.haptics is a boolean");
    ck(config_set(&c, "orientation", "landscape") == 1 && !strcmp(c.orientation, "landscape") &&
       config_set(&c, "orientation", "sideways") == 0 && !strcmp(c.orientation, "landscape"), "orientation=portrait|landscape");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "touch.haptics=0\n") && strstr(buf, "orientation=landscape\n"), "both are written back");
    /* #143, #161: split_step, 0 off / 1 sprites / 2 wipe (the old booleans keep their meaning), unset by default and not written until set */
    ck(c.split_step == -1 && strstr(buf, "split_step") == NULL, "split_step starts unset and is not written");
    ck(config_set(&c, "split_step", "1") == 1 && c.split_step == 1 && config_set(&c, "split_step", "maybe") == 0 && c.split_step == 1,
       "split_step=1 is sprites; junk is refused");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "split_step=1\n") != NULL, "split_step=1 is written back");
    { Config z; config_init(&z); config_parse(&z, "split_step=off\n"); ck(z.split_step == 0, "split_step=off is 0"); }
    { Config z; config_init(&z); config_parse(&z, "split_step=on\n"); ck(z.split_step == 1, "split_step=on is sprites (1)"); }
    { Config z; config_init(&z); config_parse(&z, "split_step=2\n"); char out[256]; config_render(&z, out, sizeof out);
      ck(z.split_step == 2 && strstr(out, "split_step=2\n") != NULL, "split_step=2 is the wipe, written back as 2"); }
    { Config z; config_init(&z); config_parse(&z, "split_step=wipe\n"); ck(z.split_step == 2, "split_step=wipe is 2"); }
    { Config z; config_init(&z); config_parse(&z, "split_step=sprites\n"); ck(z.split_step == 1, "split_step=sprites is 1"); }
    { Config z; config_init(&z); config_parse(&z, "split_step=3\n"); ck(z.split_step == -1, "split_step=3 is not a style"); }
    /* #161: smooth_lock, a boolean, unset (off) by default and not written until set */
    ck(c.smooth_lock == -1 && strstr(buf, "smooth_lock") == NULL, "smooth_lock starts unset and is not written");
    ck(config_set(&c, "smooth_lock", "on") == 1 && c.smooth_lock == 1 && config_set(&c, "smooth_lock", "2") == 0 && c.smooth_lock == 1,
       "smooth_lock is a boolean");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "smooth_lock=1\n") != NULL, "smooth_lock=1 is written back");
    { Config z; config_init(&z); config_parse(&z, "smooth_lock=0\n"); ck(z.smooth_lock == 0, "smooth_lock=0 is off"); }
    /* #150: fix_feather, a boolean, unset (off) by default and not written until set */
    ck(c.fix_feather == -1 && strstr(buf, "fix_feather") == NULL, "fix_feather starts unset and is not written");
    ck(config_set(&c, "fix_feather", "on") == 1 && c.fix_feather == 1 && config_set(&c, "fix_feather", "2") == 0 && c.fix_feather == 1,
       "fix_feather is a boolean");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "fix_feather=1\n") != NULL, "fix_feather=1 is written back");
    /* #148: fast_talk, a boolean, unset (off) by default and not written until set */
    ck(c.fast_talk == -1 && strstr(buf, "fast_talk") == NULL, "fast_talk starts unset and is not written");
    ck(config_set(&c, "fast_talk", "yes") == 1 && c.fast_talk == 1 && config_set(&c, "fast_talk", "maybe") == 0 && c.fast_talk == 1,
       "fast_talk is a boolean");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "fast_talk=1\n") != NULL, "fast_talk=1 is written back");
    { Config z; config_init(&z); config_parse(&z, "fast_talk=off\n"); ck(z.fast_talk == 0, "fast_talk=off is 0"); }
    /* #145: speed, FF33 1..10 as --speed; #152: modern_ui, a boolean; both unset and unwritten until set */
    ck(c.speed == -1 && c.modern_ui == -1 && !strstr(buf, "speed=") && !strstr(buf, "modern_ui"), "speed and modern_ui start unset and are not written");
    ck(config_set(&c, "speed", "4") == 1 && c.speed == 4, "speed=4 (the F9 digit 6)");
    ck(config_set(&c, "speed", "0") == 0 && config_set(&c, "speed", "11") == 0 && config_set(&c, "speed", "fast") == 0 && c.speed == 4,
       "speed outside 1..10 is refused and leaves it");
    ck(config_set(&c, "modern_ui", "on") == 1 && c.modern_ui == 1 && config_set(&c, "modern_ui", "2") == 0 && c.modern_ui == 1, "modern_ui is a boolean");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "speed=4\n") && strstr(buf, "modern_ui=1\n"), "both are written back");
    { Config z; config_init(&z); config_parse(&z, "speed=10\nmodern_ui=0\n"); ck(z.speed == 10 && z.modern_ui == 0, "...and read again"); }
    /* #154: modern_controls and touch.speed_strip, booleans, unset and unwritten until set */
    ck(c.modern_controls == -1 && c.touch_speed_strip == -1 && !strstr(buf, "modern_controls") && !strstr(buf, "speed_strip"),
       "modern_controls and touch.speed_strip start unset and are not written");
    ck(config_set(&c, "modern_controls", "on") == 1 && c.modern_controls == 1 && config_set(&c, "modern_controls", "2") == 0 && c.modern_controls == 1,
       "modern_controls is a boolean");
    ck(config_set(&c, "touch.speed_strip", "1") == 1 && c.touch_speed_strip == 1 && config_set(&c, "touch.speed_strip", "x") == 0, "touch.speed_strip is a boolean");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "modern_controls=1\n") && strstr(buf, "touch.speed_strip=1\n"), "both are written back");
    { Config z; config_init(&z); config_parse(&z, "modern_controls=0\ntouch.speed_strip=off\n"); ck(z.modern_controls == 0 && z.touch_speed_strip == 0, "...and read again"); }
    /* #157: touch.height, a named level, unset (Middle) and unwritten until set */
    ck(c.touch_height == -1 && !strstr(buf, "touch.height"), "touch.height starts unset and is not written");
    ck(config_set(&c, "touch.height", "high") == 1 && c.touch_height == 3, "touch.height takes a name");
    ck(config_set(&c, "touch.height", "0") == 1 && c.touch_height == 0, "...or its digit");
    ck(config_set(&c, "touch.height", "5") == 0 && config_set(&c, "touch.height", "top") == 0 && c.touch_height == 0, "...and refuses anything else");
    c.touch_height = 4; config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "touch.height=highest\n") != NULL, "touch.height is written back by name");
    { Config z; config_init(&z); config_parse(&z, "touch.height=low\n"); ck(z.touch_height == 1, "...and read again"); }
    /* #160: touch.pills, top or bottom, unset (top) and unwritten until set */
    ck(c.touch_pills == -1 && !strstr(buf, "touch.pills"), "touch.pills starts unset and is not written");
    ck(config_set(&c, "touch.pills", "bottom") == 1 && c.touch_pills == 1, "touch.pills=bottom");
    ck(config_set(&c, "touch.pills", "middle") == 0 && config_set(&c, "touch.pills", "1") == 0 && c.touch_pills == 1, "...refuses anything but top / bottom");
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "touch.pills=bottom\n") != NULL, "touch.pills is written back by name");
    ck(config_set(&c, "touch.pills", "top") == 1 && c.touch_pills == 0, "touch.pills=top");
    { Config z; config_init(&z); config_parse(&z, "touch.pills=bottom\n"); ck(z.touch_pills == 1, "...and read again"); }
}

int main(void)
{
    t_defaults();  printf("ok\n");
    t_parse();     printf("ok\n");
    t_bad();       printf("ok\n");
    t_bools();     printf("ok\n");
    t_roundtrip(); printf("ok\n");
    t_save();      printf("ok\n");
    t_paths();     printf("ok\n");
    t_binds();     printf("ok\n");
    t_autoatk();   printf("ok\n");
    t_ctl_jump();  printf("ok\n");
    t_menu();      printf("ok\n");
    t_menu_split(); printf("ok\n");
    t_menu_remember(); printf("ok\n");
    t_menu_arm();  printf("ok\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
