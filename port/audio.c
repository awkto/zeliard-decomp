/* audio.c — the sound back end.
 *
 * Three pieces, in the shape of the originals:
 *   MSC*.DRV   the score interpreter (msd.c), ticked every 2nd INT 8
 *   SND*.DRV   the sound-effect interpreter below, ticked every INT 8, reading
 *              its tracks and OPL patches straight out of the .DRV file
 *              (the Tandy / PCjr one is sndjr.c)
 *   the chip   opl2.c (AdLib), a PIT-style square wave (PC speaker) or
 *              sn76496.c (Tandy / PCjr, fed by MSCJR's and SNDJR's port C0h writes)
 * The INT 8 clock is the original's 236.7 Hz, derived from the sample counter,
 * so the tempo is right whatever the frame rate is.
 *
 * Hex tags in the effect driver are addresses in disasm/SNDADLIB.asm (`A`) and
 * disasm/SNDSTD.asm (`S`); both files are loaded at (BASE+FF0):1100. */
#include "audio.h"
#include "msd.h"
#include "opl2.h"
#include "sn76496.h"
#include "sndjr.h"
#include "sar.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HAVE_SDL
#include <SDL.h>
#endif

#define DRV_BASE 0x1100
#define INT8_HZ  (1193182.0 / 0x13B1)          /* 236.70 Hz, PIT divisor 0x13B1 */
double audio_int8_hz(void) { return INT8_HZ; }

/* fight.bin 9E53 (and the same records for the town maps): the level record's
 * music index selects one of these {archive, resource} pairs.  Archive n is
 * ZELRES(n+1).SAR; the driver's own byte is 1-based, so 0x2F -> index 46. */
static const MusicRes MUSIC[14] = {
    { "mgt1", 1, 46 }, { "ugm1", 1, 48 }, { "mgt2", 1, 47 }, { "ugm2", 1, 49 },
    { "mus1", 2, 85 }, { "mus2", 2, 86 }, { "mus3", 2, 87 }, { "mus4", 2, 88 },
    { "mus5", 2, 89 }, { "mus6", 2, 90 }, { "mus7", 2, 91 }, { "mus8", 2, 92 },
    { "mbos", 2, 93 }, { "mmao", 2, 95 },
};
const MusicRes *audio_music_table(int *n) { if (n) *n = 14; return MUSIC; }

/* =====================================================================
 * SND*.DRV — the sound-effect driver
 * ===================================================================== */

typedef struct SfxChan {
    uint16_t pos, durtab;
    uint8_t  opl_ch, claim_bit;
    uint8_t  flags;                 /* bit0 ended, bit6 vibrato on, bit7 direction */
    uint8_t  remaining, att, block, nflags, gate, conn;
    uint16_t fnum_block, divisor;
    int8_t   detune;
    int16_t  vib_offset;
    uint8_t  vib_frac, vib_delay, vib_note_scale, vib_start;
    uint8_t  vib_mul_up, vib_mul_down, vib_len_up, vib_len_down, vib_ctl, vib_half;
    uint16_t vib_step_up, vib_step_down;
    uint16_t patch;
} SfxChan;

typedef struct Sfx {
    uint8_t *drv;
    size_t   len;
    int      adlib;
    unsigned tab, entry, neff;       /* effect table, bytes per record, records */
    unsigned patches, fnum, vibsc, opoff, pitch;
    SfxChan  ch[2];
    int      nch;
    uint8_t  tempo, acc, skip, prio, idle, ended, claim, off;
    uint16_t durtabs;
    /* output hooks */
    Opl2    *opl;
    uint8_t  spk_own;               /* S 12E2: INT 60h AX=4, the speaker is ours */
    uint16_t spk_div;
} Sfx;

static uint8_t  sb(const Sfx *s, unsigned a)
{ a -= DRV_BASE; return a < s->len ? s->drv[a] : 0xFF; }
static uint16_t sw(const Sfx *s, unsigned a) { return (uint16_t)(sb(s, a) | sb(s, a + 1) << 8); }
static uint8_t  sfetch(Sfx *s, SfxChan *c) { return sb(s, c->pos++); }

static void sfx_opl(Sfx *s, uint8_t r, uint8_t v) { if (s->opl) opl2_write(s->opl, r, v); }

/* A 1319: carrier (and, for additive patches, modulator) level = patch level +
 * attenuation/2, clamped to 3F. */
static void sfx_set_level(Sfx *s, SfxChan *c)
{
    if (!s->adlib) return;
    unsigned m = sb(s, s->opoff + c->opl_ch);
    unsigned q = c->patch;
    int bl = c->att >> 1;
    int mod = sb(s, q + 2);
    if (c->conn & 1) { int l = (mod & 0x3F) + bl; if (l > 0x3F) l = 0x3F; mod = (mod & 0xC0) | l; }
    sfx_opl(s, (uint8_t)(0x40 + m), (uint8_t)mod);
    int car = sb(s, q + 3);
    int l = (car & 0x3F) + bl; if (l > 0x3F) l = 0x3F;
    sfx_opl(s, (uint8_t)(0x43 + m), (uint8_t)((car & 0xC0) | l));
}

/* A 1433 */
static void sfx_write_freq(Sfx *s, SfxChan *c)
{
    if (!s->adlib) return;
    unsigned v = (unsigned)((c->fnum_block + c->vib_offset) & 0x1FFF);
    if (c->nflags & 0x40) v |= 0x2000;
    sfx_opl(s, (uint8_t)(0xA0 + c->opl_ch), (uint8_t)(v & 0xFF));
    sfx_opl(s, (uint8_t)(0xB0 + c->opl_ch), (uint8_t)(v >> 8));
}

/* A 125F / S 1231 */
static void sfx_vib_load(Sfx *s, SfxChan *c, unsigned si)
{
    c->flags &= (uint8_t)~0x40;
    uint8_t d = sb(s, si);
    if (!d) return;
    c->flags |= 0x40;
    c->vib_start = d;
    c->vib_mul_up = sb(s, si + 1); c->vib_mul_down = sb(s, si + 2);
    c->vib_len_up = sb(s, si + 3); c->vib_len_down = sb(s, si + 4);
    c->vib_ctl = sb(s, si + 5);
    c->nflags &= (uint8_t)~0x02;
}

/* A 1292: 9-byte OPL patch {20,23,40,43,60,63,80,83, waveform/feedback} */
static void sfx_patch(Sfx *s, SfxChan *c, int n)
{
    if (!s->adlib) return;
    unsigned q = s->patches + 9u * (unsigned)n;
    c->patch = (uint16_t)q;
    unsigned m = sb(s, s->opoff + c->opl_ch);
    sfx_opl(s, (uint8_t)(0x40 + m), 0xFF); sfx_opl(s, (uint8_t)(0x43 + m), 0xFF);
    sfx_opl(s, (uint8_t)(0x20 + m), sb(s, q + 0));
    sfx_opl(s, (uint8_t)(0x23 + m), sb(s, q + 1));
    sfx_opl(s, (uint8_t)(0x60 + m), sb(s, q + 4));
    sfx_opl(s, (uint8_t)(0x63 + m), sb(s, q + 5));
    sfx_opl(s, (uint8_t)(0x80 + m), sb(s, q + 6));
    sfx_opl(s, (uint8_t)(0x83 + m), sb(s, q + 7));
    uint8_t b8 = sb(s, q + 8);
    sfx_opl(s, (uint8_t)(0xE0 + m), (uint8_t)(((b8 << 2) | (b8 >> 6)) & 3));
    sfx_opl(s, (uint8_t)(0xE3 + m), (uint8_t)(((b8 << 4) | (b8 >> 4)) & 3));
    c->conn = (uint8_t)(b8 & 0x0F);
    sfx_opl(s, (uint8_t)(0xC0 + c->opl_ch), (uint8_t)(b8 & 0x0F));
    sfx_set_level(s, c);
    s->claim |= c->claim_bit;                       /* A 130F */
}

/* A 1409 / S 12F3 */
static void sfx_set_pitch(Sfx *s, SfxChan *c, int p)
{
    int i = p - 1; if (i < 0) i = 0; if (i > 11) i = 11;
    c->vib_note_scale = sb(s, s->vibsc + i);
    if (s->adlib)
        c->fnum_block = (uint16_t)((sw(s, s->fnum + 2 * i) + (int16_t)c->detune) | (c->block << 10));
    else
        c->divisor = (uint16_t)((sw(s, s->pitch + 2 * i) + (int16_t)c->detune) >> (c->block & 7));
}

static void sfx_release(Sfx *s, SfxChan *c)         /* A 142D */
{
    c->nflags &= (uint8_t)~0x40;
    if (s->adlib) sfx_write_freq(s, c);
    else s->spk_own = 0;
}

static void sfx_end_track(Sfx *s, SfxChan *c)       /* A 150C / S 1400 range */
{
    c->flags |= 1;
    if (++s->ended >= s->nch) {
        s->idle = 0xFF; s->prio = 0; s->claim = 0;
        if (!s->adlib) s->spk_own = 0;
    }
}

static void sfx_command(Sfx *s, SfxChan *c, uint8_t b)
{
    if (b < 0xC0) {                                  /* 80-BF patch */
        if (s->adlib) sfx_patch(s, c, b & 0x3F);
        return;
    }
    if (b < 0xD0) {                                  /* A 1367: relative volume */
        int v = (int8_t)(uint8_t)(b << 4) >> 2;
        int bl = c->att;
        if (v >= 0) { bl = (bl - (v + 4)) & 0xFF; if (bl & 0xC0) bl = 0; }
        else        { bl = (bl - v) & 0xFF;       if (bl & 0xC0) bl = 0x3F; }
        c->att = (uint8_t)bl;
        sfx_set_level(s, c);
        return;
    }
    if (b < 0xD8) { c->block = (uint8_t)(b & 7); return; }
    if (b < 0xE0) { c->gate = sb(s, c->durtab + (b & 7)); return; }
    switch (b) {
    case 0xE0: s->tempo = sfetch(s, c); return;
    case 0xE1: c->detune = (int8_t)sfetch(s, c); return;
    case 0xE2: { uint8_t d = sb(s, c->pos); sfx_vib_load(s, c, c->pos); c->pos++; if (d) c->pos += 5; return; }
    case 0xE3: c->block--; return;
    case 0xE4: c->block++; return;
    case 0xE5:
        if (s->adlib) { c->att = sfetch(s, c); sfx_set_level(s, c); }
        else sfetch(s, c);                            /* S 125D: the speaker has no volume */
        return;
    case 0xE7: c->nflags |= 0x20; return;
    case 0xE9: case 0xEA: case 0xEB:
        if (!s->adlib) sfetch(s, c);                  /* S 125D */
        return;
    case 0xF0: c->durtab = (uint16_t)(s->durtabs + 8u * sfetch(s, c)); return;
    case 0xFF: sfx_end_track(s, c); return;
    default: return;                                  /* E6/E8/EC-EF and F1-FE are nops */
    }
}

static void sfx_note(Sfx *s, SfxChan *c, uint8_t b)   /* A 13B0 / S 1282 */
{
    c->nflags &= (uint8_t)~0x10;
    if (sb(s, c->pos) == 0xE7) c->nflags |= 0x10;
    c->remaining = sb(s, c->durtab + (b >> 4));
    if (!c->remaining) c->remaining = 1;
    int p = b & 0x0F;
    if (p == 0) { sfx_release(s, c); return; }
    if (p == 0x0F) return;
    sfx_set_pitch(s, c, p);
    uint8_t n = c->nflags;
    c->nflags &= (uint8_t)~0x20;
    if (!(n & 0x20)) {
        c->vib_delay = c->vib_start; c->vib_offset = 0; c->vib_frac = 0x80;
        c->nflags &= (uint8_t)~0x02;
        c->nflags |= 0x40;
        if (!s->adlib) s->spk_own = 0xFF;             /* S 12E2: int60 AX=4 CL=FF */
    }
    if (s->adlib) sfx_write_freq(s, c);
}

static void sfx_vibrato(Sfx *s, SfxChan *c)           /* A 1458 / S 1332 */
{
    if (!(c->flags & 0x40)) return;
    if (--c->vib_delay) return;
    if (!(c->nflags & 0x02)) {
        unsigned shift = s->adlib ? 0 : (c->block & 7);
        c->vib_step_up = (uint16_t)((c->vib_mul_up * c->vib_note_scale) >> shift);
        c->vib_step_down = (uint16_t)((c->vib_mul_down * c->vib_note_scale) >> shift);
        c->vib_half = (uint8_t)(((c->vib_ctl & 0x80) ? c->vib_len_down : c->vib_len_up) >> 1);
        c->vib_frac = 0x80;
        c->flags = (uint8_t)((c->flags & 0x7F) | (c->vib_ctl & 0x80));
        c->nflags |= 0x02;
    }
    c->vib_delay = (uint8_t)(c->vib_ctl & 0x1F);
    if (!c->vib_delay) c->vib_delay = 1;
    if (--c->vib_half == 0) {
        if (c->flags & 0x80) { c->vib_half = c->vib_len_up; c->flags &= (uint8_t)~0x80; }
        else                 { c->vib_half = c->vib_len_down; c->flags |= 0x80; }
        if (!c->vib_half) c->vib_half = 1;
    }
    if (!(c->flags & 0x80)) {
        unsigned f = c->vib_frac + (c->vib_step_up & 0xFF);
        c->vib_frac = (uint8_t)f;
        c->vib_offset = (int16_t)(c->vib_offset + (c->vib_step_up >> 8) + (f >> 8));
    } else {
        int f = (int)c->vib_frac - (int)(c->vib_step_down & 0xFF);
        c->vib_frac = (uint8_t)f;
        c->vib_offset = (int16_t)(c->vib_offset - (c->vib_step_down >> 8) - (f < 0 ? 1 : 0));
    }
    if (s->adlib) sfx_write_freq(s, c);
}

static void sfx_chan_tick(Sfx *s, SfxChan *c)         /* A 11B4 / S 118A */
{
    if (c->flags & 1) return;                         /* A 11BA: ended, no vibrato */
    if (s->skip) { sfx_vibrato(s, c); return; }       /* A 11C6 falls into 1458   */
    if (--c->remaining != 0) {
        if (c->gate >= c->remaining && !(c->nflags & 0x10)) sfx_release(s, c);
        sfx_vibrato(s, c);
        return;
    }
    for (int guard = 0; guard < 4096; guard++) {
        uint8_t b = sfetch(s, c);
        if (b < 0x80) { sfx_note(s, c, b); break; }
        sfx_command(s, c, b);
        if (c->flags & 1) break;
    }
    sfx_vibrato(s, c);
}

/* A 110D / S 110D: the FF75 request */
static void sfx_start(Sfx *s, int id)
{
    if (s->off || id <= 0 || (unsigned)id > s->neff) return;
    unsigned rec = s->tab + s->entry * (unsigned)(id - 1);
    uint8_t prio = sb(s, rec);
    if (prio < s->prio) return;                       /* A 112A: lower priority loses */
    s->prio = prio;
    for (int i = 0; i < s->nch; i++) {
        SfxChan *c = &s->ch[i];
        memset(c, 0, sizeof *c);
        c->pos = sw(s, rec + 1 + 2 * i);
        c->remaining = 1; c->block = 3; c->gate = 1; c->att = 0x7F;
        c->opl_ch = (uint8_t)(4 + i); c->claim_bit = (uint8_t)(1 + i);
    }
    s->durtabs = sw(s, rec + 1 + 2 * s->nch);
    s->idle = 0; s->ended = 0; s->tempo = 0x7F; s->acc = 0; s->claim = 0;
    if (!s->adlib) s->spk_own = 0;
}

/* A 1188 / S 1166: one INT 8 tick */
static void sfx_tick(Sfx *s, int *request)
{
    if (*request) { sfx_start(s, *request); *request = 0; }
    if (s->idle || !s->drv) return;
    unsigned a = (unsigned)s->acc + s->tempo;
    s->skip = (uint8_t)(a > 0xFF ? 0xFF : 0);
    s->acc = (uint8_t)a;
    for (int i = 0; i < s->nch; i++) sfx_chan_tick(s, &s->ch[i]);
    if (!s->adlib) {
        SfxChan *c = &s->ch[0];
        s->spk_div = (uint16_t)((c->divisor + c->vib_offset) << 3);
    }
}

static int sfx_load(Sfx *s, const char *dir, int adlib)
{
    FILE *f = game_fopen(dir, adlib ? "SNDADLIB.DRV" : "SNDSTD.DRV");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0x600) { fclose(f); return -1; }
    uint8_t *d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); fclose(f); return -1; }
    fclose(f);
    free(s->drv);
    memset(s, 0, sizeof *s);
    s->drv = d; s->len = (size_t)n; s->adlib = adlib; s->idle = 0xFF;
    if (adlib) {
        s->tab = 0x1743; s->entry = 7; s->nch = 2;
        s->patches = 0x2020; s->fnum = 0x1576; s->vibsc = 0x158E; s->opoff = 0x159A;
    } else {
        s->tab = 0x1502; s->entry = 5; s->nch = 1;
        s->pitch = 0x1430; s->vibsc = 0x1448;
    }
    /* the records run up to the first track, which gives the effect count */
    unsigned first = sw(s, s->tab + 1);
    s->neff = first > s->tab ? (first - s->tab) / s->entry : 0;
    return 0;
}

/* =====================================================================
 * The mixer / front end
 * ===================================================================== */

typedef struct Audio {
    int      on, backend, rate;
    const char *dir;
    Opl2     opl;
    Sn76496  sn;
    MsdPlayer music;
    Sfx      sfx;
    SndJr    jr;
    /* test tap: every byte that reaches the SN76496, with the INT 8 tick it came on */
    void   (*tap)(void *u, int tick, uint8_t byte);
    void    *tap_u;
    int      int8_count;
    uint8_t *score;                  /* the resource the player is reading */
    int      music_idx, music_locked, music_hold;
    int      sfx_request;
    /* #155: --fast-talk's printer blips, spaced (audio_sfx_pace): a short queue the driver takes one from every q_gap
     * ticks, cutting the previous blip a tick before (sfx_queue_tick).  q_gap = 0: requests go to sfx_request as ever. */
    int      q_id[4], q_n, q_gap, q_last, q_since, q_cut, q_own;   /* q_last: the gap the queued ones keep after pacing ends */
    double   tick_acc;
    int      div2;
    /* a one-pole DC blocker: the half/abs-sine OPL waveforms have a large DC
     * component that the real card's output stage removes */
    double   dc_x1, dc_y1;
    /* PC speaker */
    double   spk_phase;
    uint16_t spk_div, spk_music;     /* spk_music: the score's divisor at its last tick (#155's cut hands the speaker back) */
    int      spk_on;
    /* WAV dump */
    FILE    *wav;
    long     wav_frames;
    /* SDL */
    int      dev_open;
#ifdef HAVE_SDL
    SDL_AudioDeviceID dev;
#endif
} Audio;

static Audio A;

static void opl_sink(void *u, uint8_t reg, uint8_t val) { opl2_write(&((Audio *)u)->opl, reg, val); }

/* port C0h: MSCJR.DRV and SNDJR.DRV both write here */
static void sn_sink(void *u, uint8_t byte)
{
    Audio *a = u;
    sn76496_write(&a->sn, byte);
    if (a->tap) a->tap(a->tap_u, a->int8_count, byte);
}
/* INT 60h AX=5 from SNDJR.DRV */
static void sn_claim(void *u, uint8_t cl) { msd_claim_sn(&((Audio *)u)->music, cl); }

static int music_mode(void)
{
    return A.backend == AUDIO_ADLIB ? MSD_ADLIB : A.backend == AUDIO_TANDY ? MSD_JR : MSD_STD;
}

static void audio_lock(void)
{
#ifdef HAVE_SDL
    if (A.dev_open) SDL_LockAudioDevice(A.dev);
#endif
}
static void audio_unlock(void)
{
#ifdef HAVE_SDL
    if (A.dev_open) SDL_UnlockAudioDevice(A.dev);
#endif
}

/* #155: the spaced blips.  A blip that is still sounding when the next is due is cut a tick before it (the AdLib
 * note keyed off, the speaker handed back; a key-on on a note that is already on starts no new attack, so without
 * the cut the letters ran into one tone; the Tandy voices' envelopes ran on the same way).  A request the game
 * made through the slot (sfx_request: another effect) takes the driver from the queue's blip as before. */
static int sfx_queue_active(void)
{
    return A.q_own && !(A.backend == AUDIO_TANDY ? A.jr.idle : A.sfx.idle);
}
static void sfx_queue_cut(void)
{
    if (A.backend == AUDIO_TANDY) { sndjr_cut(&A.jr); return; }
    for (int i = 0; i < A.sfx.nch; i++) if (!(A.sfx.ch[i].flags & 1)) sfx_release(&A.sfx, &A.sfx.ch[i]);
    A.sfx.idle = 0xFF; A.sfx.prio = 0;      /* the driver is free (the claim stays: the next blip takes the channels at once) */
    if (A.backend == AUDIO_SPEAKER) { A.spk_div = A.spk_music; A.spk_on = A.spk_music != 0; }   /* now, not at the score's next tick */
}
static void sfx_queue_tick(void)
{
    if (A.sfx_request) A.q_own = 0;                                 /* the game's own request wins the driver */
    if (A.q_since < 1 << 20) A.q_since++;
    if (!A.q_n || A.sfx_request) return;
    const int gap = A.q_gap ? A.q_gap : A.q_last;
    /* AdLib, speaker: a tick of silence before the next blip.  Tandy: SNDJR's notes start on its half-rate tempo
     * clock, which a new effect does not reset (K 110D), so every other blip sounds a tick late; it is cut as the
     * next one starts (its voices re-attack from the patch's level) */
    const int pre = A.backend != AUDIO_TANDY;
    if (pre && !A.q_cut && A.q_since + 1 >= gap && sfx_queue_active()) { sfx_queue_cut(); A.q_cut = 1; return; }
    if (!A.q_cut && A.q_since < gap) return;
    if (!pre && sfx_queue_active()) sfx_queue_cut();
    A.sfx_request = A.q_id[0];
    memmove(A.q_id, A.q_id + 1, sizeof A.q_id[0] * (size_t)--A.q_n);
    A.q_since = 0; A.q_cut = 0; A.q_own = 1;
}

/* one 236.7 Hz INT 8 tick: the sound driver every tick, the music driver every
 * second one (STICK's [FF10] then [FF0C], docs/MUSIC.md section 1) */
static void int8_tick(void)
{
    if (A.q_gap || A.q_n) sfx_queue_tick();
    if (A.backend == AUDIO_TANDY) {
        sndjr_tick(&A.jr, &A.sfx_request);
        msd_jr_int8(&A.music);
        A.int8_count++;
        return;
    }
    uint8_t was = A.sfx.claim;
    sfx_tick(&A.sfx, &A.sfx_request);
    if (A.backend == AUDIO_ADLIB && A.sfx.claim != was) msd_claim_opl(&A.music, A.sfx.claim);
    if (--A.div2 <= 0) {
        A.div2 = 2;
        msd_driver_tick(&A.music);
        if (A.backend == AUDIO_SPEAKER) {
            uint16_t d = msd_speaker_divisor(&A.music);
            A.spk_div = d; A.spk_on = d != 0; A.spk_music = d;
        }
    }
    if (A.backend == AUDIO_SPEAKER && A.sfx.spk_own) { A.spk_div = A.sfx.spk_div; A.spk_on = 1; }
}

static double speaker_sample(void)
{
    if (!A.spk_on || A.spk_div < 2) return 0.0;
    double hz = 1193182.0 / A.spk_div;
    A.spk_phase += hz / A.rate;
    if (A.spk_phase >= 1.0) A.spk_phase -= floor(A.spk_phase);
    return A.spk_phase < 0.5 ? 0.35 : -0.35;
}

/* host fast-forward (hold Shift): the INT 8 clock runs `ff` times faster while the OPL2 / SN76496 /
 * speaker sample rate stays put, so the score's tempo and the effects' pace rise and pitch does not
 * (a fast-forwarded tape that keeps its pitch).  Written by the main thread, read by SDL's audio
 * thread once per callback chunk: a single int, so SDL_atomic. */
#ifdef HAVE_SDL
static SDL_atomic_t g_ff = {1};
static int ff_get(void) { return SDL_AtomicGet(&g_ff); }
void audio_set_turbo(int mult) { SDL_AtomicSet(&g_ff, mult < 1 ? 1 : mult > 16 ? 16 : mult); }
#else
static volatile int g_ff = 1;
static int ff_get(void) { return g_ff; }
void audio_set_turbo(int mult) { g_ff = mult < 1 ? 1 : mult > 16 ? 16 : mult; }
#endif
int audio_turbo(void) { return ff_get(); }

static void render(float *out, int n)
{
    const double tick_step = INT8_HZ * ff_get() / A.rate;  /* one read per chunk: the rate never changes mid-chunk */
    for (int i = 0; i < n; i++) {
        A.tick_acc += tick_step;
        while (A.tick_acc >= 1.0) { A.tick_acc -= 1.0; int8_tick(); }
        double v = A.backend == AUDIO_ADLIB ? opl2_sample(&A.opl)
                 : A.backend == AUDIO_TANDY ? sn76496_sample(&A.sn) : speaker_sample();
        double y = v - A.dc_x1 + 0.9993 * A.dc_y1;
        A.dc_x1 = v; A.dc_y1 = y; v = y;
        if (v > 1.0) v = 1.0;
        if (v < -1.0) v = -1.0;
        out[i] = (float)v;
    }
}

#ifdef HAVE_SDL
static void sdl_cb(void *u, Uint8 *stream, int bytes)
{
    (void)u;
    int n = bytes / (int)sizeof(int16_t);
    static float buf[4096];
    int16_t *o = (int16_t *)stream;
    while (n > 0) {
        int k = n > 4096 ? 4096 : n;
        render(buf, k);
        for (int i = 0; i < k; i++) o[i] = (int16_t)(buf[i] * 30000.0f);
        o += k; n -= k;
    }
}
#endif

int audio_sfx_load(const char *dir, int backend)
{
    if (backend == AUDIO_TANDY) { free(A.sfx.drv); A.sfx.drv = NULL; return sndjr_load(&A.jr, dir); }
    sndjr_free(&A.jr);
    return sfx_load(&A.sfx, dir, backend == AUDIO_ADLIB);
}

int audio_init(const char *dir, int backend, int want_sdl)
{
    audio_shutdown();                   /* a re-init must not orphan A.sfx.drv / A.score */
    memset(&A, 0, sizeof A);
    A.dir = dir; A.backend = backend; A.rate = 44100; A.music_idx = -1; A.div2 = 1;
    A.jr.sn = sn_sink; A.jr.sn_u = &A; A.jr.claim = sn_claim; A.jr.claim_u = &A;
    if (backend == AUDIO_TANDY) {
        if (sndjr_load(&A.jr, dir) != 0) fprintf(stderr, "note: no SNDJR.DRV (no sound effects)\n");
    } else if (sfx_load(&A.sfx, dir, backend == AUDIO_ADLIB) != 0)
        fprintf(stderr, "note: no %s (no sound effects)\n",
                backend == AUDIO_ADLIB ? "SNDADLIB.DRV" : "SNDSTD.DRV");
    A.sfx.opl = &A.opl;
    A.music.opl = opl_sink; A.music.opl_u = &A;
    A.music.sn = sn_sink; A.music.sn_u = &A;
    A.music.mode = music_mode();
    A.music.stopped = 0xFF;
#ifdef HAVE_SDL
    if (want_sdl) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            fprintf(stderr, "note: no audio device (%s)\n", SDL_GetError());
        } else {
            SDL_AudioSpec want, have;
            memset(&want, 0, sizeof want);
            want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 1;
            want.samples = 1024; want.callback = sdl_cb;
            A.dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
            if (!A.dev) fprintf(stderr, "note: no audio device (%s)\n", SDL_GetError());
            else { A.rate = have.freq; A.dev_open = 1; }
        }
    }
#else
    (void)want_sdl;
#endif
    opl2_reset(&A.opl, A.rate);
    sn76496_init(&A.sn, SN_CLOCK_TANDY, A.rate);
    A.on = 1;
#ifdef HAVE_SDL
    if (A.dev_open) SDL_PauseAudioDevice(A.dev, 0);
#endif
    return 0;
}

void audio_shutdown(void)
{
    /* no early-out on !A.on: audio_sfx_load() fills A.sfx without audio_init()
     * (the tests do exactly that), and those buffers still need releasing */
    audio_dump_close();
#ifdef HAVE_SDL
    if (A.dev_open) { SDL_CloseAudioDevice(A.dev); A.dev_open = 0; }
#endif
    free(A.sfx.drv); A.sfx.drv = NULL;
    sndjr_free(&A.jr);
    free(A.score); A.score = NULL;
    A.on = 0;
}

int audio_active(void) { return A.on; }
const char *audio_backend_name(void)
{
    return A.backend == AUDIO_ADLIB ? "AdLib (OPL2)" : A.backend == AUDIO_TANDY ? "Tandy / PCjr (SN76496)" : "PC speaker";
}

int audio_backend_by_name(const char *s)
{
    if (!s) return -1;
    if (!strcmp(s, "adlib") || !strcmp(s, "opl2") || !strcmp(s, "opl")) return AUDIO_ADLIB;
    if (!strcmp(s, "speaker") || !strcmp(s, "pc-speaker") || !strcmp(s, "pcspeaker")) return AUDIO_SPEAKER;
    if (!strcmp(s, "tandy") || !strcmp(s, "pcjr") || !strcmp(s, "jr") || !strcmp(s, "sn76496")) return AUDIO_TANDY;
    return -1;
}
const char *audio_backend_key(int b) { return b == AUDIO_SPEAKER ? "speaker" : b == AUDIO_TANDY ? "tandy" : "adlib"; }

/* ------------------------------------------------------------ WAV dump */
static void wav_header(FILE *f, int rate, long frames)
{
    unsigned data = (unsigned)(frames * 2), riff = 36 + data;
    uint8_t h[44];
    memcpy(h, "RIFF", 4);
    h[4] = (uint8_t)riff; h[5] = (uint8_t)(riff >> 8); h[6] = (uint8_t)(riff >> 16); h[7] = (uint8_t)(riff >> 24);
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16; h[17] = h[18] = h[19] = 0;
    h[20] = 1; h[21] = 0; h[22] = 1; h[23] = 0;
    h[24] = (uint8_t)rate; h[25] = (uint8_t)(rate >> 8); h[26] = (uint8_t)(rate >> 16); h[27] = (uint8_t)(rate >> 24);
    unsigned br = (unsigned)rate * 2;
    h[28] = (uint8_t)br; h[29] = (uint8_t)(br >> 8); h[30] = (uint8_t)(br >> 16); h[31] = (uint8_t)(br >> 24);
    h[32] = 2; h[33] = 0; h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4);
    h[40] = (uint8_t)data; h[41] = (uint8_t)(data >> 8); h[42] = (uint8_t)(data >> 16); h[43] = (uint8_t)(data >> 24);
    fwrite(h, 1, 44, f);
}

int audio_dump_open(const char *path)
{
    if (!A.on) return -1;
    A.wav = fopen(path, "wb");
    if (!A.wav) return -1;
    wav_header(A.wav, A.rate, 0);
    A.wav_frames = 0;
    return 0;
}

void audio_dump_close(void)
{
    if (!A.wav) return;
    fseek(A.wav, 0, SEEK_SET);
    wav_header(A.wav, A.rate, A.wav_frames);
    fclose(A.wav);
    A.wav = NULL;
}

void audio_advance_ms(double ms)
{
    if (!A.wav) return;
    int n = (int)(ms * A.rate / 1000.0 + 0.5);
    static float buf[2048];
    static int16_t pcm[2048];
    while (n > 0) {
        int k = n > 2048 ? 2048 : n;
        render(buf, k);
        for (int i = 0; i < k; i++) pcm[i] = (int16_t)(buf[i] * 30000.0f);
        fwrite(pcm, sizeof(int16_t), (size_t)k, A.wav);
        A.wav_frames += k;
        n -= k;
    }
}

/* ------------------------------------------------------------- control */
/* ------------------------------------------------------------ the game's view of the driver
 * What fight.bin sees of the music driver -- [C8] the score the level record named, the FF-page
 * fade rate/level/stopped bytes, and [9F02] "a score is loaded, start it at 6270" -- kept apart
 * from the audio device so a headless --trace run (no device) carries the same state, and the
 * harness can diff it (music_idx, music_fade, music_level, music_stopped, music_restart).
 * Driver ticks (118.35 Hz) arrive from audio_music_model_ticks(), ten per game frame. */
static struct {
    uint8_t c8, fade, level, stopped, restart, wait;
    int     pending;                 /* 9EFA: the index 7E93 found changed, -1 = none */
    int     restart_idx;             /* what 7F5D loaded to arena:3000 */
} M = { 0xFF, 0, 0, 0, 0, 1, -1, -1 };

static void model_start(int idx)     /* INT 60h AX=0: reset the fade, un-stop */
{
    M.c8 = (uint8_t)idx; M.fade = M.level = M.stopped = M.restart = 0; M.wait = 1;
    M.pending = M.restart_idx = -1;
}
uint8_t audio_model_c8(void)      { return M.c8; }
uint8_t audio_model_fade(void)    { return M.fade; }
uint8_t audio_model_level(void)   { return M.level; }
uint8_t audio_model_stopped(void) { return M.stopped; }
uint8_t audio_model_restart(void) { return M.restart; }
/* STD 0328 fade_step: every FF24 driver ticks FF25 += 4; the add that wraps stops the driver */
void audio_music_model_ticks(int n)
{
    for (; n > 0; n--) {
        if (M.stopped || !M.fade) continue;
        if (--M.wait) continue;
        M.wait = M.fade;
        if (M.level + 4 > 0xFF) { M.fade = 0; M.stopped = 0xFF; M.level = 0xFF; }
        else M.level = (uint8_t)(M.level + 4);
    }
}

/* INT 60h AX=0 on the resource named by the 9E53 table */
static void device_start(int idx)
{
    if (!A.on) return;
    size_t len;
    uint8_t *res = sar_load(A.dir, MUSIC[idx].archive, MUSIC[idx].index, 1, &len);
    if (!res) { fprintf(stderr, "note: cannot load %s.MSD\n", MUSIC[idx].name); return; }
    const uint8_t *blob; size_t bl;
    if (msd_split(res, len, &blob, &bl)) { free(res); return; }
    audio_lock();
    free(A.score);
    A.score = res;
    A.music.opl = opl_sink; A.music.opl_u = &A;
    A.music.sn = sn_sink; A.music.sn_u = &A;
    if (msd_start(&A.music, A.score + (blob - res), bl, music_mode()) != 0)
        A.music.stopped = 0xFF;
    A.music_idx = idx;
    audio_unlock();
}

/* ------------------------------------------------------------- control */
void audio_music(int idx)
{
    if (A.music_locked || A.music_hold || idx < 0 || idx >= 14) return;
    if (idx == M.c8 && !M.stopped && !(A.on && A.music.stopped)) return;
    model_start(idx);
    device_start(idx);
}

/* town.bin 6196 .. 6EF8, the death return: [C8] names the town's score but nothing plays (the hero's death
 * stopped it at 99A3, FF24 stays 8) until the Sage's text is over and 6EF8 starts it. */
void audio_music_town_idx(int idx)
{
    if (A.music_locked || A.music_hold || idx < 0 || idx >= 14) return;
    audio_music_stop();
    M.c8 = (uint8_t)idx; M.pending = -1; M.restart = 0;
}

void audio_music_tear_exit(int to_mpa0)
{
    if (A.music_locked || A.music_hold) return;
    if (M.pending < 0) M.pending = M.c8;                    /* 7C36: [9EFA] = [C8] even when 7E93 found no change */
    audio_music_commit();
    /* jashiin_kill: after the Tear scene into MPA0 the oracle's 9F02 stays FF through the whole fight (no 6270 start
     * until the hero dies), the score stays stopped */
    if (to_mpa0) M.restart_idx = -1;
}

void audio_music_town_queue(int idx)
{
    if (A.music_locked || A.music_hold || idx < 0 || idx >= 14) return;
    audio_music_town_idx(idx);
    M.restart = 0xFF; M.restart_idx = idx;
}

/* fight.bin 7E93, run by every cavern entry (61F3, 7A43, 7BFF): when the level record's index
 * differs from [C8], [FF24] = 10 starts fading the score that is playing, [C8] is stored and
 * the index is parked in [9EFA]; when it is the same nothing happens and the old score plays
 * on.  The fade runs on under the load and the walk-in; the score is not touched here. */
void audio_music_level(int idx)
{
    if (A.music_locked || A.music_hold || idx < 0 || idx >= 14) return;
    if (idx == M.c8) { M.pending = -1; return; }
    audio_music_fade(10);                                   /* 7EAB */
    M.c8 = (uint8_t)idx;                                    /* 7EB0 */
    M.pending = idx;                                        /* 7EB4 .. 7EB6 stosb -> 9EFA */
}

/* fight.bin 7F5D (the tail of 7EBB, reached from 7CFF after the walk-in): a parked index stops
 * the fading score (INT 60h AX=1, 7F61), sets [9F02] and loads the new score to arena:3000.
 * Nothing sounds until 6270 (audio_music_frame_end) or, for a boss map, 60D8. */
void audio_music_commit(void)
{
    if (M.pending < 0) return;
    M.restart_idx = M.pending; M.pending = -1;
    audio_music_stop();                                     /* 7F61 */
    M.restart = 0xFF;                                       /* 7F63 */
}

/* fight.bin 6270: with [9F02] set the main loop starts the loaded score (INT 60h AX=0, 6287),
 * which also clears the fade (FF24/FF25/FF26) -- after the first frame of the new map. */
void audio_music_frame_end(void)
{
    if (!M.restart || M.restart_idx < 0) return;
    int idx = M.restart_idx;
    model_start(idx);
    device_start(idx);
}

/* the end of a cavern entry (7CF4 .. 7D61 -> 6042): 7EBB's commit, then for a boss map (6078
 * `test [FF34]`) 6085..60E3 stop and start [C8]'s score at once, before the encounter card */
void audio_music_settle(int boss_map)
{
    int had = M.pending >= 0;
    audio_music_commit();
    if (had && boss_map) audio_music_frame_end();
}

/* GAME.BIN A080: with no command-line argument the boot path jumps straight
 * into opdemo, *before* any level record is read, so nothing sounds until the
 * demo starts its own score (zopn at opdemo 6223).  The port has to build its
 * scaffold Game first, and fight.bin 7E93's level-record score would then play
 * over the silent prologue (#37) -- hold it until the demo has handed back.
 * Only the 9E53 table path is held: audio_music_play_res(), which is how the
 * cutscene overlays call INT 60h AX=0, is not. */
void audio_music_hold(int on)
{
    A.music_hold = on ? 1 : 0;
}

void audio_music_force(int idx)
{
    A.music_locked = 0;
    A.music_hold = 0;                 /* --music N is an explicit override */
    if (idx < 0) audio_music_stop();
    else audio_music(idx);
    A.music_locked = 1;
}

/* the cutscene overlays call INT 60h AX=0 with DS:SI = a score they loaded
 * themselves (zopn.msd, zend.msd, mfan.msd), which the 9E53 table does not
 * name; audio_music() only knows that table, so this is the raw form. */
void audio_music_play_res(int archive, int index)
{
    M.fade = M.level = M.stopped = M.restart = 0; M.wait = 1;      /* INT 60h AX=0 (C8 stays) */
    if (!A.on) return;
    size_t len;
    uint8_t *res = sar_load(A.dir, archive, index, 1, &len);
    if (!res) return;
    const uint8_t *blob; size_t bl;
    if (msd_split(res, len, &blob, &bl)) { free(res); return; }
    audio_lock();
    free(A.score);
    A.score = res;
    A.music.opl = opl_sink; A.music.opl_u = &A;
    A.music.sn = sn_sink; A.music.sn_u = &A;
    if (msd_start(&A.music, A.score + (blob - res), bl, music_mode()) != 0)
        A.music.stopped = 0xFF;
    A.music_idx = -1;
    audio_unlock();
}

/* ------------------------------------------------------------ score clock
 * The game reads [FF21] (the score's F1 sync byte) as a *game* input: MAO2's
 * start gate, A3A7.  The audio thread's player is real-time and absent in a
 * headless/--no-music run, so a second, silent player follows the frame count:
 * one game frame = 20 INT 8 ticks (4 * speed 5), the music driver runs on every
 * second one (docs/MUSIC.md section 1).  The harness needs this to be a function
 * of frames alone (docs/HARNESS.md section 6, jashiin_fight). */
static MsdPlayer V;
static uint8_t *V_res;
static int V_on;
static void clock_sink(void *u, uint8_t reg, uint8_t val) { (void)u; (void)reg; (void)val; }

int audio_clock_start(const char *dir, int idx, int pre_ticks)
{
    audio_clock_stop();
    if (idx < 0 || idx >= 14) return -1;
    size_t len;
    uint8_t *res = sar_load(dir, MUSIC[idx].archive, MUSIC[idx].index, 1, &len);
    if (!res) return -1;
    const uint8_t *blob; size_t bl;
    if (msd_split(res, len, &blob, &bl)) { free(res); return -1; }
    memset(&V, 0, sizeof V);
    V.opl = clock_sink;
    if (msd_start(&V, res + (blob - res), bl, MSD_STD)) { free(res); return -1; }
    V_res = res; V_on = 1;
    for (int i = 0; i < pre_ticks; i++) msd_driver_tick(&V);
    return 0;
}
void audio_clock_stop(void) { free(V_res); V_res = NULL; V_on = 0; }
int  audio_clock_on(void) { return V_on; }
void audio_clock_frame(void) { if (V_on) for (int i = 0; i < 10; i++) msd_driver_tick(&V); }
int  audio_clock_sync0(void) { return V_on ? V.sync[0] : 0; }

int audio_music_stopped(void)
{
    return A.on ? (A.music.stopped != 0) : 1;
}

int audio_music_sync0(void)
{
    return A.on ? A.music.sync[0] : 0;
}

void audio_music_sync0_clear(void)
{
    if (A.on) { audio_lock(); A.music.sync[0] = 0; audio_unlock(); }
}

void audio_music_stop(void)
{
    M.stopped = 0xFF;                                   /* AX=1: FF26 = FF, FF24/FF25 stay */
    if (!A.on) return;
    audio_lock(); msd_stop(&A.music); A.music_idx = -1; audio_unlock();
}
/* town.bin 6EF8..6F05: the shop's return restarts the town score from its
 * first bar (INT 60h AX=0 on arena:3000 again), whether or not it was stopped. */
void audio_music_restart(int idx)
{
    audio_music_stop();
    audio_music(idx);
}
void audio_music_pause(int on)
{
    if (!A.on) return;
    audio_lock(); msd_pause(&A.music, on); audio_unlock();
}
void audio_music_fade(int rate)
{
    M.fade = (uint8_t)rate; M.wait = 1;
    audio_music_model_ticks(9);         /* the poke lands early in a frame: the driver's next tick (wait = 1) steps
                                         * at once and 8 more run before the 717F boundary.  The hero's death fade
                                         * (998B, rate 8) fixes the 9: the oracle's FF25 steps at 8 ticks (2, 3, 4, 5, 7
                                         * ...) match 9 + 10 per frame.  Other pokes land elsewhere in their frame, and
                                         * frames are not all the same length (a boss kill's), so FF25 is not compared */
    if (!A.on) return;
    audio_lock(); A.music.sync[3] = (uint8_t)rate; A.music.fade_wait = 1; audio_unlock();
}
/* F1: INT 60h AX=2 CL = the current off-flag.  Returns the new state. */
int audio_music_enable(int on)
{
    if (!A.on) return 0;
    audio_lock(); msd_enable(&A.music, on); audio_unlock();
    return on;
}
/* F2: FF27, the sound driver's own off flag (SNDADLIB 1115) */
int audio_sfx_enable(int on)
{
    if (!A.on) return 0;
    audio_lock();
    if (A.backend == AUDIO_TANDY) { sndjr_enable(&A.jr, on); if (!on) A.sfx_request = 0; audio_unlock(); return on; }
    A.sfx.off = (uint8_t)(on ? 0 : 0xFF);
    if (!on) { A.sfx.idle = 0xFF; A.sfx.prio = 0; A.sfx.claim = 0; A.sfx_request = 0; }
    audio_unlock();
    return on;
}

/* the effects the game handed to the sound driver since the last trace boundary, "05.05.1D" (#133): the
 * oracle lists the ids of the writes to FF75 the same way, tracediff compares them as "sfx".  Kept with the
 * device off too (headless --trace). */
static char sfx_trace_ids[512];
static size_t sfx_trace_n;
const char *audio_sfx_take(void)
{
    static char out[512];
    memcpy(out, sfx_trace_ids, sfx_trace_n); out[sfx_trace_n] = 0;
    sfx_trace_n = 0;
    return out;
}

/* a request the game has made: it goes in the trace's list now (the oracle's list is the writes to FF75) */
void audio_sfx_note(int id)
{
    if (id > 0 && sfx_trace_n + 4 < sizeof sfx_trace_ids)
        sfx_trace_n += (size_t)snprintf(sfx_trace_ids + sfx_trace_n, 4, "%s%02X", sfx_trace_n ? "." : "", id & 0xFF);
}

/* and the sound driver takes it at its next tick */
void audio_sfx_play(int id)
{
    if (!A.on || id <= 0) return;
    audio_lock();
    if (A.q_gap) {                      /* #155: spaced; a queue that has fallen behind drops its oldest */
        if (A.q_n == (int)(sizeof A.q_id / sizeof A.q_id[0])) memmove(A.q_id, A.q_id + 1, sizeof A.q_id[0] * (size_t)--A.q_n);
        A.q_id[A.q_n++] = id;
    } else A.sfx_request = id;
    audio_unlock();
}

void audio_sfx_pace(int gap)
{
    if (!A.on || gap == A.q_gap) return;
    audio_lock();
    if (A.q_gap) A.q_last = A.q_gap;      /* the blips already queued still play, spaced as they were */
    A.q_gap = gap < 0 ? 0 : gap;
    audio_unlock();
}

void audio_sfx_request(int id)
{
    audio_sfx_note(id);
    audio_sfx_play(id);
}

int audio_sfx_count(void) { return A.jr.drv ? (int)A.jr.neff : (int)A.sfx.neff; }

int audio_sfx_entry(int id, int *prio, unsigned *t0, unsigned *t1, unsigned *durtab)
{
    Sfx *s = &A.sfx;
    if (A.jr.drv && !s->drv) return sndjr_entry(&A.jr, id, prio, t0, t1, durtab);
    if (!s->drv || id <= 0 || (unsigned)id > s->neff) return -1;
    unsigned rec = s->tab + s->entry * (unsigned)(id - 1);
    if (prio) *prio = sb(s, rec);
    if (t0) *t0 = sw(s, rec + 1);
    if (t1) *t1 = s->nch > 1 ? sw(s, rec + 3) : 0;
    if (durtab) *durtab = sw(s, rec + 1 + 2 * s->nch);
    return 0;
}

/* ------------------------------------------------------- test hooks */
void audio_chip_tap(void (*fn)(void *u, int tick, uint8_t byte), void *u)
{ A.tap = fn; A.tap_u = u; }

void audio_run_ticks(int n)
{
    if (!A.on) return;
    for (int i = 0; i < n; i++) int8_tick();
}

int audio_int8_count(void) { return A.int8_count; }
