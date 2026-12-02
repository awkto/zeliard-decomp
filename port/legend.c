/* legend.c -- the in-game legend / compendium (issue #149); see legend.h.
 *
 * Where every number comes from:
 *   items      drugpro (ZELRES2[15] @A000): names B08A, per-town prices B10C (9 x 8 {u8 hi, u16 lo}),
 *              the shopkeeper's descriptions AB3A; the effects are select.bin's (ZELRES2[1]) potion
 *              code A452.. as status.c ports it, Holy Water's refill from select.bin's own table A520
 *   key items  select.bin AAF3 (the shoes and the cape), fight.bin's "You get ..." messages 9A1E..
 *              (the Key, the lion's head Key, the two crests); what they do is physics.c / combat.c's
 *   weapons    armrpro (ZELRES2[12]): names AD05, per-town prices BAA7 -> 9 x 12, descriptions B3DE,
 *              shield durability A6BF; attack from fight.bin's 98B8 table (9851, combat.c)
 *   spells     select.bin AAB8 names; fight.bin 98BE damage; kenjpro (ZELRES2[17]) A380 charges by level
 *   towns      the ten town maps (ZELRES2[36..45]): the label record C004, the town id C006, the doors
 *              C009 (which shops); STDPLY.BIN's stock masks D2/DB/C9; innapro A2D1, bankpro A8FA,
 *              kenjpro ACBD (the sage's name) and A2AC (his level cap)
 *   bosses     each boss overlay's [A002] block (+3 HP, +5 EXP, +9 name, +B almas; boss.c), the boss
 *              room's level record pokes (72F1, the "beaten" flag) and its after-the-boss contents
 *              (mapview.c); the damage rules are the port's boss_*.c, each line citing its address
 *   enemies    each cavern AI overlay's header (A008 EXP, A010 contact, A006 drops; enemy.c) and the
 *              31 system maps' object records (which classes a cavern has); the starting HP is code
 *              in every overlay (ai_eaiN.c), copied below with the address the port cites.
 */
#include "legend.h"
#include "sar.h"
#include "map.h"
#include "mapview.h"
#include "town.h"
#include "enemy.h"
#include "boss.h"
#include "player.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N(a) (int)(sizeof (a) / sizeof (a)[0])

const char *legend_title(int pg)
{
    static const char *const T[LG_PAGES] = { "Items", "Weapons & shields", "Spells", "Towns", "Bosses", "Enemies" };
    return pg >= 0 && pg < LG_PAGES ? T[pg] : "";
}

/* --------------------------------------------------------------- text */
void legend_plain(const uint8_t *s, size_t max, char *out, size_t n)
{
    size_t k = 0;
    if (!n) return;
    for (size_t i = 0; s && i < max && k + 1 < n; i++) {
        uint8_t c = s[i];
        if (c < 0x20 || c >= 0x7F) break;               /* 0 / 0x0C / 0x11 / 0xFF end a page of shop text */
        if (c == '\\') c = '\'';                        /* the font's apostrophe (font.grp 0x5C) */
        if (c == '/') c = ' ';                          /* 706C: a line break */
        if (c == ' ' && k && out[k - 1] == ' ') continue;
        out[k++] = (char)c;
    }
    out[k] = 0;
}

int legend_wrap(const char *s, int w, char out[][LEGEND_TEXT], int max)
{
    int n = 0;
    if (w >= LEGEND_TEXT) w = LEGEND_TEXT - 1;
    while (s && *s && n < max) {
        while (*s == ' ') s++;
        if (!*s) break;
        int len = (int)strlen(s), cut = len;
        if (len > w) {
            cut = w;
            while (cut > 0 && s[cut] != ' ') cut--;
            if (cut == 0) cut = w;                      /* one word longer than a line */
        }
        int e = cut;
        while (e > 0 && s[e - 1] == ' ') e--;
        memcpy(out[n], s, (size_t)e); out[n][e] = 0;
        n++;
        s += cut;
    }
    return n;
}

/* ---------------------------------------------------------- the loading */
static uint16_t rd16(const uint8_t *img, size_t len, unsigned base, unsigned a)
{
    if (a < base || a - base + 1 >= len) return 0;
    return (uint16_t)(img[a - base] | img[a - base + 1] << 8);
}
static uint8_t rd8(const uint8_t *img, size_t len, unsigned base, unsigned a)
{
    return (a >= base && a - base < len) ? img[a - base] : 0;
}
static const uint8_t *rdp(const uint8_t *img, size_t len, unsigned base, unsigned a, size_t *left)
{
    if (a < base || a - base >= len) { *left = 0; return NULL; }
    *left = len - (a - base);
    return img + (a - base);
}
/* the NUL-terminated string a pointer table entry points at */
static void rd_name(const uint8_t *img, size_t len, unsigned base, unsigned tbl, int i, char *out, size_t n)
{
    size_t left;
    const uint8_t *p = rdp(img, len, base, rd16(img, len, base, tbl + 2u * (unsigned)i), &left);
    out[0] = 0;
    if (p) legend_plain(p, left, out, n);
}
static char *rd_text(const uint8_t *img, size_t len, unsigned base, unsigned tbl, int i)
{
    size_t left;
    const uint8_t *p = rdp(img, len, base, rd16(img, len, base, tbl + 2u * (unsigned)i), &left);
    char buf[1024];
    buf[0] = 0;
    if (p) legend_plain(p, left, buf, sizeof buf);
    char *s = malloc(strlen(buf) + 1);
    if (s) strcpy(s, buf);
    return s;
}
static uint32_t rd24(const uint8_t *img, size_t len, unsigned base, unsigned a)
{
    return (uint32_t)rd8(img, len, base, a) << 16 | rd16(img, len, base, a + 1);
}

static void missing(LegendData *d, const char *what)
{
    size_t k = strlen(d->missing);
    snprintf(d->missing + k, sizeof d->missing - k, "%s%s", k ? ", " : "", what);
}

/* a "You get the X." record of fight.bin's 9A1E table -> "X" */
static void msg_object(const uint8_t *fb, size_t len, unsigned a, char *out, size_t n)
{
    size_t left;
    const uint8_t *p = rdp(fb, len, 0x6000, a + 2, &left);        /* {u16 x, text, FF} */
    char buf[64];
    buf[0] = 0;
    if (p) legend_plain(p, left, buf, sizeof buf);
    const char *s = buf;
    static const char *const PRE[] = { "You get the ", "You get a ", "Get the ", "You get " };
    for (int i = 0; i < N(PRE); i++) if (!strncmp(s, PRE[i], strlen(PRE[i]))) { s += strlen(PRE[i]); break; }
    snprintf(out, n, "%s", s);
    size_t k = strlen(out);
    while (k && (out[k - 1] == '.' || out[k - 1] == ' ')) out[--k] = 0;
    if (out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 32);
}

/* The enemies' starting HP: code in every overlay, `if (!hp) hp = N` (docs/ENEMIES.md §2).
 * The port's ai_eaiN.c carries the same constants at the addresses noted; -1 = immune
 * (never takes a hit), 0 = a lower half of a tall enemy (never hit; the upper one is). */
static const int16_t ENEMY_HP[8][8] = {
    {  2,  2,  1,  1, 0, 0, 0, 0 },     /* eai1 A276 A3F3 A44B A523 */
    {  8,  0,  4,  2, 3, 3, 0, 0 },     /* eai2 A384 (tall) A6D8 .. A92F; class 5 = class 4's code */
    {  2,  2,  4,  4, 0, 0, 0, 0 },     /* eai3 */
    {  8, 16, -1, -1, 2, 0, 0, 0 },     /* eai4: 2/3 icicles, immune */
    { 24,  0, 16,  8, 8, 0, 0, 0 },     /* eai5 */
    { 48,  0, 16,  8, -1, 0, 0, 0 },    /* eai6: 4 falling rock */
    { 16,  0, 64,  0, 8, 0, 0, 0 },     /* eai7 */
    {100,  0, 48, 64, 96, 0, 0, 0 },    /* eai8 */
};
/* What the port calls them (docs/ENEMIES.md): the game names none of its cavern enemies. */
static const char *const ENEMY_WHAT[8][8] = {
    { "Bat", "Snail", "Frog", "Hedgehog" },
    { "Tall plant shooter", NULL, "Blue slime", "Red hopping shooter", "Green bird", "Red bird (placed in no map)" },
    { "Ceiling spider", "Red hopper", "Burrowing snake", "Charging beetle" },
    { "Shell crawler", "Dividing green slime", "Icicle", "Icicle", "Spinning blade" },
    { "Tall spitter", NULL, "Dividing slime", "Turning charger", "Diving floater" },
    { "Tall ghost", NULL, "Flying fish", "Charging beast", "Falling rock" },
    { "Tall ranged walker", NULL, "Tall spitter", NULL, "Fast hedgehog" },
    { "Tall charger", NULL, "Walker", "Sentry gunner", "Flying chaser" },
};
/* The few with a rule about what hurts them (the port's ai_eaiN.c, docs/ENEMIES.md) */
static const char *enemy_rule(int cav, int cls)
{
    if (cav == 4 && cls == 1) return "Only Fuego, Lanzar, Guerra, the Enchantment sword or a hit on an odd frame hurt it; anything else splits it (eai4 A512).";
    if (cav == 5 && cls == 2) return "Only Fuego, Lanzar, Guerra or the Enchantment sword hurt it; anything else splits it (eai5 A641).";
    if (cav == 6 && cls == 0) return "The sword only (eai6 A42E discards magic); it can be hit only while it shows itself to shoot.";
    if (cav == 4 && (cls == 2 || cls == 3)) return "Cannot be hurt; it falls when you pass under it.";
    if (cav == 6 && cls == 4) return "Cannot be hurt; it falls when you pass under it.";
    return NULL;
}

static int boss_sort_key(int ai)                   /* the order you meet them */
{
    static const int ORD[] = { BOSS_CRAB, BOSS_TAKO, BOSS_TORI, BOSS_ZELA, BOSS_MEDA, BOSS_LEGA,
                               BOSS_ZEL2, BOSS_DRGN, BOSS_AKMA, BOSS_MAO1, BOSS_MAO2 };
    for (int i = 0; i < N(ORD); i++) if (ORD[i] == ai) return i;
    return 99;
}

static void load_shops(LegendData *d, const char *dir)
{
    size_t len;
    uint8_t *img = sar_load(dir, 1, 12, 1, &len);               /* armrpro */
    if (img) {
        for (int i = 0; i < 12; i++) {
            rd_name(img, len, 0xA000, 0xAD05, i, d->arm_name[i], sizeof d->arm_name[i]);
            d->arm_desc[i] = rd_text(img, len, 0xA000, 0xB3DE, i);
        }
        for (int t = 0; t < LEGEND_IDS; t++) {
            unsigned tb = rd16(img, len, 0xA000, 0xBAA7 + 2u * (unsigned)t);
            for (int i = 0; i < 12; i++) d->arm_price[t][i] = rd24(img, len, 0xA000, tb + 3u * (unsigned)i);
        }
        for (int i = 0; i < 6; i++) d->shield_dur[i] = rd16(img, len, 0xA000, 0xA6BF + 2u * (unsigned)i);
        free(img);
    } else missing(d, "the weapon shop");
    img = sar_load(dir, 1, 15, 1, &len);                        /* drugpro */
    if (img) {
        for (int i = 0; i < 8; i++) {
            rd_name(img, len, 0xA000, 0xB08A, i, d->drug_name[i], sizeof d->drug_name[i]);
            d->drug_desc[i] = rd_text(img, len, 0xA000, 0xAB3A, i);
        }
        for (int t = 0; t < LEGEND_IDS; t++) {
            unsigned tb = rd16(img, len, 0xA000, 0xB10C + 2u * (unsigned)t);
            for (int i = 0; i < 8; i++) d->drug_price[t][i] = rd24(img, len, 0xA000, tb + 3u * (unsigned)i);
        }
        free(img);
    } else missing(d, "the potion shop");
    img = sar_load(dir, 1, 16, 1, &len);                        /* innapro */
    if (img) { for (int t = 0; t < LEGEND_IDS; t++) d->inn_price[t] = rd16(img, len, 0xA000, 0xA2D1 + 2u * (unsigned)t); free(img); }
    else missing(d, "the inn");
    img = sar_load(dir, 1, 13, 1, &len);                        /* bankpro */
    if (img) {
        for (int t = 0; t < LEGEND_IDS; t++) {
            d->bank_in[t] = rd8(img, len, 0xA000, 0xA8FA + 2u * (unsigned)t);
            d->bank_out[t] = rd8(img, len, 0xA000, 0xA8FA + 2u * (unsigned)t + 1);
        }
        free(img);
    } else missing(d, "the bank");
    img = sar_load(dir, 1, 17, 1, &len);                        /* kenjpro */
    if (img) {
        for (int t = 0; t < 8; t++) {
            size_t left;
            const uint8_t *p = rdp(img, len, 0xA000, rd16(img, len, 0xA000, 0xACBD + 2u * (unsigned)t), &left);
            d->sage_name[t][0] = 0;
            if (p && left > 4) {                                /* {x4, y, xoff, len, text} */
                size_t n = p[3] < left - 4 ? p[3] : left - 4;
                char buf[24]; if (n > sizeof buf - 1) n = sizeof buf - 1;
                memcpy(buf, p + 4, n); buf[n] = 0;
                const char *s = !strncmp(buf, "The ", 4) ? buf + 4 : buf;
                snprintf(d->sage_name[t], sizeof d->sage_name[t], "%.23s", s);
            }
            d->sage_cap[t] = rd8(img, len, 0xA000, 0xA2AC + (unsigned)t);
        }
        for (int l = 0; l < 16; l++) {
            d->level_hp[l] = rd16(img, len, 0xA000, 0xA380 + 9u * (unsigned)l);
            for (int i = 0; i < 7; i++) d->level_magic[l][i] = rd8(img, len, 0xA000, 0xA380 + 9u * (unsigned)l + 2u + (unsigned)i);
            d->exp_next[l] = rd16(img, len, 0xA000, 0xA28C + 2u * (unsigned)l);
        }
        free(img);
    } else missing(d, "the sage");
}

static void load_select_fight(LegendData *d, const char *dir)
{
    size_t len;
    uint8_t *img = sar_load(dir, 1, 1, 1, &len);                /* select.bin */
    if (img) {
        for (int i = 0; i < 7; i++) rd_name(img, len, 0xA000, 0xAAB8, i, d->spell_name[i], sizeof d->spell_name[i]);
        for (int i = 1; i < 6; i++) {
            /* AAF3: two strings a slot ("Feruza", "      shoes"): print them as one name */
            unsigned a = rd16(img, len, 0xA000, 0xAAF3 + 2u * (unsigned)i);
            char a1[24], a2[24];
            size_t left;
            const uint8_t *p = rdp(img, len, 0xA000, a, &left);
            a1[0] = a2[0] = 0;
            if (p) {
                legend_plain(p, left, a1, sizeof a1);
                size_t k = strlen((const char *)p) + 1;
                if (k < left) legend_plain(p + k, left - k, a2, sizeof a2);
            }
            const char *b = a2; while (*b == ' ') b++;
            snprintf(d->worn_name[i], sizeof d->worn_name[i], "%s %s", a1, b);
        }
        for (int i = 0; i < 6; i++) d->holy_water[i] = rd16(img, len, 0xA000, 0xA520 + 2u * (unsigned)i);
        free(img);
    } else missing(d, "the status screen");
    img = sar_load(dir, 1, 0, 1, &len);                         /* fight.bin @6000 */
    if (img) {
        for (int i = 0; i < 6; i++) d->sword_base[i] = rd8(img, len, 0x6000, 0x98B8 + (unsigned)i);
        for (int i = 0; i < 7; i++) d->magic_base[i] = rd8(img, len, 0x6000, 0x98BE + (unsigned)i);
        for (int i = 0; i < 9; i++) d->hazard[i] = rd8(img, len, 0x6000, 0x7516 + (unsigned)i);
        msg_object(img, len, 0x9A72, d->msg_key, sizeof d->msg_key);
        msg_object(img, len, 0x9BCB, d->msg_lion, sizeof d->msg_lion);
        msg_object(img, len, 0x9AF3, d->msg_hero_crest, sizeof d->msg_hero_crest);
        msg_object(img, len, 0x9B2C, d->msg_glory_crest, sizeof d->msg_glory_crest);
        free(img);
    } else missing(d, "fight.bin");
    FILE *f = game_fopen(dir, "STDPLY.BIN");
    if (f) { if (fread(d->stdply, 1, sizeof d->stdply, f) < 0xE9) missing(d, "STDPLY.BIN"); fclose(f); }
    else missing(d, "STDPLY.BIN");
}

static void load_towns(LegendData *d, const char *dir)
{
    static TownMap tm;
    d->ntowns = 0;
    for (int t = 0; t < LEGEND_TOWNS; t++) {
        memset(&tm, 0, sizeof tm);
        if (town_load_map(&tm, dir, t)) { missing(d, "a town map"); continue; }
        char lab[24];
        legend_plain((const uint8_t *)tm.label, sizeof tm.label, lab, sizeof lab);
        snprintf(d->town_label[t], sizeof d->town_label[t], "%s", lab);
        d->town_id[t] = tm.town_id;
        d->town_shops[t] = 0;
        for (int i = 0; i < tm.ndoors; i++) if (tm.doors[i].dest < 8) d->town_shops[t] |= (uint8_t)(1u << tm.doors[i].dest);
        town_free_map(&tm);
        d->ntowns = t + 1;
    }
}

/* the boss room's 72F1 pokes into the player's page (< 0x100): what "beaten" sets */
static void boss_flags(LegendBoss *b, const Map *m)
{
    b->nflag = 0;
    if (!m->raw || !m->lvl_off) return;
    for (size_t o = m->lvl_off + 8; o + 4 <= m->rawlen && b->nflag < 4; o += 4) {
        unsigned addr = (unsigned)(m->raw[o] | m->raw[o + 1] << 8);
        if (addr == 0xFFFF) break;
        if (addr < 0xFF && m->raw[o + 2]) { b->flag_addr[b->nflag] = (uint8_t)addr; b->flag_val[b->nflag] = m->raw[o + 2]; b->nflag++; }
    }
    if (b->nflag) return;
    /* MP8D (Alguien) pokes nothing into the page: take the exit door its pokes give the room
     * (the C00A poke: 12-byte door records), whose flag 7B25 sets as the hero walks out of it.
     * Uncertain by nature: that says "left the room", which only a beaten boss lets you do. */
    for (size_t o = m->lvl_off + 8; o + 4 <= m->rawlen; o += 4) {
        unsigned addr = (unsigned)(m->raw[o] | m->raw[o + 1] << 8), val = (unsigned)(m->raw[o + 2] | m->raw[o + 3] << 8);
        if (addr == 0xFFFF) break;
        if (addr != 0xC00A || val < 0xC000) continue;
        for (size_t r = val - 0xC000; r + 12 <= m->rawlen && (m->raw[r] | m->raw[r + 1] << 8) != 0xFFFF; r += 12) {
            unsigned fp = (unsigned)(m->raw[r + 9] | m->raw[r + 10] << 8);
            if (fp < 0x100 && m->raw[r + 11]) { b->flag_addr[0] = (uint8_t)fp; b->flag_val[0] = m->raw[r + 11]; b->nflag = 1; b->by_door = 1; return; }
        }
    }
}

static void load_boss(LegendData *d, const char *dir, int ai, int map, const Map *m, const MapViewWorld *w)
{
    if (d->nboss >= LEGEND_BOSSES) return;
    for (int i = 0; i < d->nboss; i++) if (d->boss[i].ai == ai) return;
    LegendBoss *b = &d->boss[d->nboss];
    memset(b, 0, sizeof *b);
    b->ai = ai; b->map = map;
    AiOverlay o;
    if (ai_load(&o, dir, ai)) { missing(d, "a boss overlay"); return; }
    unsigned info = rd16(o.img, o.len, 0xA000, 0xA002);
    b->hp = rd16(o.img, o.len, 0xA000, info + 3);
    b->exp = rd16(o.img, o.len, 0xA000, info + 5);
    b->almas = rd16(o.img, o.len, 0xA000, info + 0xB);
    unsigned np = rd16(o.img, o.len, 0xA000, info + 9);
    size_t left;
    const uint8_t *p = rdp(o.img, o.len, 0xA000, np, &left);
    if (p && left > 4) {
        size_t n = p[3] < left - 4 ? p[3] : left - 4;
        legend_plain(p + 4, n, b->name, sizeof b->name);
        size_t k = strlen(b->name);
        while (k && b->name[k - 1] == ' ') b->name[--k] = 0;
        char *s = b->name; while (*s == ' ') s++;
        memmove(b->name, s, strlen(s) + 1);
    }
    ai_unload(&o);
    if (m) boss_flags(b, m);
    if (w && map >= 0 && w->m[map].ok) {
        static MapViewItem it[MAPVIEW_MAX_ITEMS];
        int n = mapview_items(&w->m[map], NULL, 0, NULL, it, MAPVIEW_MAX_ITEMS);
        for (int i = 0; i < n && b->nafter < 4; i++) {
            if (!it[i].label[0]) continue;
            int dup = 0;
            for (int k = 0; k < b->nafter; k++) if (!strcmp(b->after[k], it[i].label)) dup = 1;
            if (!dup) snprintf(b->after[b->nafter++], sizeof b->after[0], "%s", it[i].label);
        }
    }
    d->nboss++;
}

static void load_caverns(LegendData *d, const char *dir)
{
    static Map m;
    MapViewWorld *w = malloc(sizeof *w);
    if (w && !mapview_world_load(w, dir)) { free(w); w = NULL; }
    int seen[10][8];
    memset(seen, 0, sizeof seen);
    int ai_of[10];
    for (int c = 0; c < 10; c++) ai_of[c] = -1;
    for (int i = 0; i < LEGEND_MAPS; i++) {
        memset(&m, 0, sizeof m);
        if (map_load_system(&m, dir, i)) { map_free(&m); missing(d, "a cavern map"); continue; }
        snprintf(d->map_name[i], sizeof d->map_name[i], "%s", m.name);
        const uint8_t *pr = map_place_record(&m);
        d->map_place[i][0] = 0;
        if (pr) legend_plain(pr + 4, pr[3], d->map_place[i], sizeof d->map_place[i]);
        d->map_cavern[i] = m.cavern; d->map_ai[i] = m.ai;
        int c = m.cavern;
        if (boss_overlay_p(m.ai)) load_boss(d, dir, m.ai, i, &m, w);
        else if (c >= 1 && c <= 8) {
            if (!d->cavern_place[c][0]) snprintf(d->cavern_place[c], sizeof d->cavern_place[c], "%s", d->map_place[i]);
            ai_of[c] = m.ai;
            for (int k = 0; k < m.nobj; k++) {
                const MapObj *ob = &m.objs[k];
                if (ob->col >= 0xFF00 || (ob->type & 0x10)) continue;      /* gone, or an item */
                seen[c][ob->type & 7]++;
            }
        }
        map_free(&m);
    }
    free(w);
    for (int c = 1; c <= 8; c++) {
        d->nenemy[c] = 0;
        if (ai_of[c] < 0) continue;
        AiOverlay o;
        if (ai_load(&o, dir, ai_of[c])) { missing(d, "an enemy overlay"); continue; }
        for (int k = 0; k < 8; k++) {
            if (!seen[c][k] || ENEMY_HP[c - 1][k] == 0) continue;    /* not placed, or a tall enemy's lower half */
            LegendEnemy *e = &d->enemy[c][d->nenemy[c]++];
            e->cls = k; e->count = seen[c][k];
            e->exp = o.exp[k]; e->contact = o.contact[k];
            const uint8_t *dl = ai_drop_list(&o, k);
            e->has_drop = dl != NULL;
            if (dl) memcpy(e->drop, dl, 4);
        }
        ai_unload(&o);
    }
    /* sort the bosses into the order they are met */
    for (int i = 1; i < d->nboss; i++)
        for (int j = i; j > 0 && boss_sort_key(d->boss[j].ai) < boss_sort_key(d->boss[j - 1].ai); j--) {
            LegendBoss t = d->boss[j]; d->boss[j] = d->boss[j - 1]; d->boss[j - 1] = t;
        }
}

int legend_load(Legend *L, const char *dir)
{
    legend_free(L);
    memset(L, 0, sizeof *L);
    LegendData *d = &L->d;
    load_shops(d, dir);
    load_select_fight(d, dir);
    load_towns(d, dir);
    load_caverns(d, dir);
    d->ok = !d->missing[0];
    return d->ok ? 0 : -1;
}

void legend_free(Legend *L)
{
    for (int i = 0; i < 12; i++) { free(L->d.arm_desc[i]); L->d.arm_desc[i] = NULL; }
    for (int i = 0; i < 8; i++) { free(L->d.drug_desc[i]); L->d.drug_desc[i] = NULL; }
    for (int p = 0; p < LG_PAGES; p++) { free(L->line[p]); L->line[p] = NULL; L->n[p] = 0; }
}

void legend_page_of(const Legend *L, const struct Game *gp, uint8_t out[256])
{
    const Game *g = (const Game *)gp;
    if (!g) { memcpy(out, L->d.stdply, 256); return; }
    memcpy(out, g->page, 256);
    page_set_gold24(out, 0x85, g->gold);                    /* player_page_push, into a copy */
    out[0x8B] = (uint8_t)g->almas; out[0x8C] = (uint8_t)(g->almas >> 8);
    out[0x8D] = g->level;
    out[0x8E] = (uint8_t)g->exp; out[0x8F] = (uint8_t)(g->exp >> 8);
    out[0x92] = g->sword; out[0x93] = g->shield;
    out[0x98] = g->keys; out[0x99] = g->lion_keys;
    out[0x9C] = g->hero_crest; out[0x9D] = g->magic_sel; out[0x9E] = g->shoes;
    memcpy(out + 0xAB, g->magic_count, 7);
    out[0xB2] = (uint8_t)g->max_hp; out[0xB3] = (uint8_t)(g->max_hp >> 8);
    memcpy(out + 0xB4, g->magic_max, 7);
    out[0xC4] = g->cur_map; out[0xC5] = g->town_map;
    out[0x49] = g->jashiin_defeated;
    out[0xE4] = g->attack_bonus;
}

/* ------------------------------------------------------------- damage */
int legend_damage(const Legend *L, int src, int level, int sword, int bonus)
{
    const LegendData *d = &L->d;
    unsigned half = (unsigned)level >> 1;
    if (src == 0) return (int)(half + 1);                               /* a stomp (8009) */
    if (src == 9) { unsigned v = ((unsigned)level + 1) * 4; return v > 255 ? 255 : (int)v; }   /* an orb */
    if (src >= 2 && src <= 8) return d->magic_base[src - 2];           /* 98BE */
    if (src != 1) return 0;
    unsigned sw = sword ? (unsigned)sword : 1;
    if (sw > 6) sw = 6;
    unsigned v = d->sword_base[sw - 1] + half;                          /* 98B8 */
    if (v > 255) return 255;
    v *= (unsigned)bonus + 1;
    return v > 255 ? 255 : (int)v;
}

int legend_boss_hit(const Legend *L, int ai, int src, int level, int sword, int bonus, int weak)
{
    unsigned d = (unsigned)legend_damage(L, src, level, sword, bonus);
    switch (ai) {
    case BOSS_CRAB: d *= 4; if (weak) d *= 2; break;                    /* boss_crab.c A351 */
    case BOSS_TAKO: d *= 2; if (weak) d *= 2; break;                    /* boss_tako.c A2DE */
    case BOSS_TORI: d *= 2; if (weak) d *= 4; break;                    /* boss_tori.c A235: the head x8 */
    case BOSS_ZELA: d >>= 1; if (src == 4) d *= 4; break;               /* boss_zela.c A224 / A228: Fuego */
    case BOSS_ZEL2: d >>= 1; break;                                     /* the same code from A228: no Fuego branch */
    case BOSS_MEDA: d >>= 3; if (src == 1 && sword >= 4) d <<= 5; break;   /* boss_meda.c A25B / A263 */
    case BOSS_LEGA: if (src == 1) d *= 2; else if (src != 9) d >>= 3; break;   /* boss_lega.c A292 / A296 */
    case BOSS_DRGN: d /= 2; if (src >= 2) d /= 4; if (weak) d *= 2; break; /* boss_drgn.c A33E */
    case BOSS_AKMA: break;                                              /* boss_akma.c A38C: as is */
    case BOSS_MAO2: d /= 2; if (src != 1) d /= 2; break;                /* boss_mao2.c A362 */
    default: return -1;
    }
    return (int)d;
}

/* what each boss's code does with a hit, in words (the same rules as above) */
static const char *boss_rule(int ai)
{
    switch (ai) {
    case BOSS_CRAB: return "Every hit does 4x; the three lower parts are its weak point (8x). Each hit pushes it back two steps (A351).";
    case BOSS_TAKO: return "Every hit does 2x; its weak parts take 4x. A clean hit moves it to its next stage (A2DE).";
    case BOSS_TORI: return "Every hit does 2x; the head takes 8x. A hit ends a dive (A235).";
    case BOSS_ZELA: return "Every hit does half; Fuego does 4x that (2x in all). Each hit pushes it back (A20F / A228).";
    case BOSS_ZEL2: return "Every hit does half, whatever you use (A228).";
    case BOSS_MEDA: return "Every hit does 1/8, but a sword hit with the Knight's sword or better does 32x that (4x in all) (A25B / A263).";
    case BOSS_LEGA: return "The sword does 2x, an orb 1x, spells 1/8 (A292 / A296).";
    case BOSS_DRGN: return "The sword does half, spells and orbs 1/8; the head takes 2x that. A body hit drives it back (A33E).";
    case BOSS_AKMA: return "Every source does its plain damage; no weak point (A38C).";
    case BOSS_MAO2: return "The sword does half, everything else a quarter. Below 200 HP it shows itself, and regains 80 HP every 32 frames until it is back at 800 (A362 / A389).";
    case BOSS_MAO1: return "Not a fight: it speaks and the room goes on (boss_mao1.c).";
    default: return NULL;
    }
}

/* ---------------------------------------------------- the spoiler rule */
/* What the player's record says has been reached.  Everything below reads the
 * 256-byte page only (no engine state), the way the original's own map patches do:
 *   a town      the start towns (the castle and Muralla, map 0 and 1) always; else the
 *               town the hero is in or will return to ([C4] / [C5] with bit 7), its
 *               sage met ([E5], one bit per sage, kenjpro), or its shop stock no longer
 *               the new-game stock (something bought or sold there: [C9..E3] vs STDPLY)
 *   a boss      every page poke its room's level record makes when it dies (72F1) is
 *               set -- the original's own "beaten" flag -- or the hero is in its room.
 *               Alguien's room (MP8D) pokes nothing into the page: its exit door's flag
 *               ([45] bit 6, set by 7B25 as the hero walks out) stands in.  Jashiin: [49].
 *   a cavern    cavern 1 always; else the hero is in it, or the boss of this cavern
 *               or of the one before it is beaten
 *   a spell     learned ([BB + n], set by the sage who teaches it)
 *   a key item  carried: the crests [9B] / [9C] (or the Glory Crest traded, [24] bit 1),
 *               the shoes and the cape in the bag [A1..A5] or worn [9E]
 * Hidden entries are counted and said to be hidden; nothing is ever guessed. */
static int stock_changed(const LegendData *d, const uint8_t *page, int id)
{
    if (id < 1 || id > LEGEND_IDS) return 0;
    for (int base = 0xC9; base <= 0xDB; base += 9)
        if (page[base + id - 1] != d->stdply[base + id - 1]) return 1;
    return 0;
}

int legend_town_reached(const Legend *L, const uint8_t *page, int t)
{
    const LegendData *d = &L->d;
    if (t <= 1) return 1;
    if (!page) return 0;
    if ((page[0xC4] & 0x80) && (page[0xC4] & 0x7F) == t) return 1;
    if ((page[0xC5] & 0x80) && (page[0xC5] & 0x7F) == t) return 1;
    int id = d->town_id[t];
    if ((d->town_shops[t] & (1u << 2)) && id >= 1 && id <= 8 && (page[0xE5] & (0x80 >> (id - 1)))) return 1;
    if ((d->town_shops[t] & ((1u << 3) | (1u << 4))) && stock_changed(d, page, id)) return 1;
    return 0;
}

int legend_boss_beaten(const Legend *L, const uint8_t *page, int i)
{
    const LegendBoss *b = &L->d.boss[i];
    if (!page) return 0;
    if (b->ai == BOSS_MAO2 && page[0x49]) return 1;                    /* [49]: Jashiin beaten (the ending flag) */
    if (b->ai == BOSS_MAO1)                                             /* his first appearance: no flag of its own */
        for (int k = 0; k < L->d.nboss; k++) if (L->d.boss[k].ai == BOSS_MAO2) return legend_boss_beaten(L, page, k);
    if (!b->nflag) return 0;
    for (int k = 0; k < b->nflag; k++) if ((page[b->flag_addr[k]] & b->flag_val[k]) != b->flag_val[k]) return 0;
    return 1;
}

static int boss_here(const Legend *L, const uint8_t *page, int i)
{
    return page && !(page[0xC4] & 0x80) && L->d.boss[i].map >= 0 && page[0xC4] == L->d.boss[i].map;
}

int legend_cavern_reached(const Legend *L, const uint8_t *page, int c)
{
    const LegendData *d = &L->d;
    if (c <= 1) return 1;
    if (!page) return 0;
    if (!(page[0xC4] & 0x80) && page[0xC4] < LEGEND_MAPS && d->map_cavern[page[0xC4]] == c) return 1;
    for (int i = 0; i < d->nboss; i++) {
        int m = d->boss[i].map;
        if (m < 0) continue;
        int bc = d->map_cavern[m];
        if ((bc == c || bc == c - 1) && d->boss[i].ai != BOSS_ZEL2 && legend_boss_beaten(L, page, i)) return 1;
    }
    return 0;
}

static int has_worn(const uint8_t *page, int id)
{
    if (!page) return 0;
    if (page[0x9E] == id) return 1;
    for (int i = 0; i < 5; i++) if (page[0xA1 + i] == id) return 1;
    return 0;
}

/* ------------------------------------------------------------ building */
typedef struct { Legend *L; int pg; int cap; } B;

static LegendLine *add(B *b, int kind, const char *label, const char *value)
{
    Legend *L = b->L;
    if (L->n[b->pg] >= LEGEND_MAX_LINES) return NULL;
    if (L->n[b->pg] >= b->cap) {
        int nc = b->cap ? b->cap * 2 : 64;
        if (nc > LEGEND_MAX_LINES) nc = LEGEND_MAX_LINES;
        LegendLine *nl = realloc(L->line[b->pg], (size_t)nc * sizeof *nl);
        if (!nl) return NULL;
        L->line[b->pg] = nl; b->cap = nc;
    }
    LegendLine *ln = &L->line[b->pg][L->n[b->pg]++];
    ln->kind = (uint8_t)kind;
    snprintf(ln->label, sizeof ln->label, "%s", label ? label : "");
    snprintf(ln->value, sizeof ln->value, "%s", value ? value : "");
    return ln;
}
static void head(B *b, const char *label, const char *value) { add(b, LGL_HEAD, label, value); }
static void row(B *b, const char *label, const char *fmt, ...)
{
    char v[LEGEND_TEXT];
    va_list ap; va_start(ap, fmt); vsnprintf(v, sizeof v, fmt, ap); va_end(ap);
    add(b, LGL_ROW, label, v);
}
static void text(B *b, const char *fmt, ...)
{
    char s[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(s, sizeof s, fmt, ap); va_end(ap);
    char w[40][LEGEND_TEXT];
    int n = legend_wrap(s, LEGEND_WRAP, w, 40);
    for (int i = 0; i < n; i++) add(b, LGL_TEXT, w[i], "");
}
static void blank(B *b) { add(b, LGL_TEXT, "", ""); }

static const char *short_town(const LegendData *d, int t)
{
    static char buf[24];
    snprintf(buf, sizeof buf, "%s", d->town_label[t]);
    char *sp = strchr(buf, ' ');                                /* "Muralla Town" -> "Muralla" */
    if (sp && sp != buf) *sp = 0;
    return buf;
}

/* the town whose weapon shop swaps the Glory Crest for the Knight's sword: town id 5 (shop.c armr_first_script) */
static const char *glory_town(const LegendData *d)
{
    for (int t = 0; t < d->ntowns; t++) if (d->town_id[t] == 5 && (d->town_shops[t] & (1u << 3))) return short_town(d, t);
    return "?";
}

/* the price rows of item i in every reached town that sells it; returns how many towns were hidden */
static int price_rows(B *b, const uint8_t *page, int hide, int armour, int i)
{
    const LegendData *d = &b->L->d;
    int hidden = 0, shown = 0;
    for (int t = 0; t < d->ntowns; t++) {
        int id = d->town_id[t];
        if (id < 1 || id > LEGEND_IDS) continue;
        if (!(d->town_shops[t] & (1u << (armour ? 3 : 4)))) continue;
        int base = armour ? (i < 6 ? 0xD2 : 0xDB) : 0xC9;
        int bit = armour ? (i < 6 ? i : i - 6) : i;
        if (!(d->stdply[base + id - 1] & (0x80 >> bit))) continue;   /* not in this town's stock */
        if (hide && !legend_town_reached(b->L, page, t)) { hidden++; continue; }
        uint32_t p = armour ? d->arm_price[id - 1][i] : d->drug_price[id - 1][i];
        char lab[32];
        snprintf(lab, sizeof lab, "  %s", short_town(d, t));
        row(b, lab, "%lu G", (unsigned long)p);
        shown++;
    }
    if (!shown && !hidden) row(b, "  Sold", "nowhere");
    if (hidden) row(b, "  Not reached", "%d town%s", hidden, hidden == 1 ? "" : "s");
    return hidden;
}

static void page_items(B *b, const uint8_t *page, int hide)
{
    const LegendData *d = &b->L->d;
    static const char *const EFFECT[8] = {
        "Restores 80 HP (select.bin A462).",
        "Restores all your HP (A483).",
        "Refills the charges of the spell you have selected (A496).",
        "Refills the charges of every spell (A4BE).",
        "Four orbs circle you; each takes 80 hits at (level+1) x 4 damage a hit (A52C, fight.bin 86FC / 9851).",
        NULL,                                                   /* Holy Water: from its table, below */
        "Your sword does one more time its damage for every Sabre Oil used: x2, x3 ... (A4DB, fight.bin 9851).",
        "Takes you back to town: in the original always Muralla; with the Fixes page's Feather to last sage on, the last sage you met (A58B, #150).",
    };
    text(b, "Bought at the potion shops; drink them from the status screen in a cavern (Enter). A shop buys one back at half its price. You carry five at most.");
    blank(b);
    for (int i = 0; i < 8; i++) {
        head(b, d->drug_name[i][0] ? d->drug_name[i] : "?", "");
        if (i == 5) {
            char s[160];
            snprintf(s, sizeof s, "Gives your shield back durability, up to its full strength: %u / %u / %u / %u / %u / %u for the six shields (select.bin A4EA, table A520).",
                     d->holy_water[0], d->holy_water[1], d->holy_water[2], d->holy_water[3], d->holy_water[4], d->holy_water[5]);
            text(b, "%s", s);
        } else text(b, "%s", EFFECT[i]);
        add(b, LGL_ROW, "Price", "");
        price_rows(b, page, hide, 0, i);
        if (d->drug_desc[i] && d->drug_desc[i][0]) text(b, "\"%s\"", d->drug_desc[i]);
        blank(b);
    }
    /* the key items */
    head(b, "Key items", "");
    text(b, "Found in the caverns, never sold.");
    struct { const char *name; const char *what; int have; } K[16];
    int nk = 0;
    K[nk].name = d->msg_key; K[nk].what = "Opens one locked door (fight.bin 7E15); used up."; K[nk++].have = 1;
    K[nk].name = d->msg_lion; K[nk].what = "Opens the doors the plain Key does not (7E15); used up."; K[nk++].have = 1;
    char hero[192];
    snprintf(hero, sizeof hero, "The sentry at %s's gate lets you pass once you have it (the town's C015 patch on [12] bit 3, set as it is taken).",
             d->ntowns > 3 ? short_town(d, 3) : "?");
    K[nk].name = d->msg_hero_crest; K[nk].what = hero; K[nk++].have = !page ? 0 : (page[0x9C] != 0 || (page[0x12] & 8));
    K[nk].name = d->msg_glory_crest;
    K[nk].what = "Take it to Tumba's weapon shop: the shopkeeper swaps it for the Knight's sword (armrpro, shop.c).";
    K[nk++].have = page && (page[0x9B] || (page[0x24] & 2));
    static const char *const WORN[6] = { NULL,
        "Worn: you jump twice as high, 4 rows (fight.bin 6F9B).",
        "Worn: the harmful floors do not hurt you (74A0).",
        "Worn: the moving floors do not push you (6A67).",
        "Worn: no sliding on the ice in cavern 4 (6D9A).",
        "Worn: the heat of cavern 7 does not hurt you (704F)." };
    for (int i = 1; i < 6; i++) { K[nk].name = d->worn_name[i]; K[nk].what = WORN[i]; K[nk++].have = has_worn(page, i); }
    int hidden = 0;
    for (int i = 0; i < nk; i++) {
        if (hide && !K[i].have) { hidden++; continue; }
        row(b, K[i].name, "");
        text(b, "  %s", K[i].what);
    }
    if (hidden) row(b, "Not found yet", "%d item%s", hidden, hidden == 1 ? "" : "s");
    text(b, "Wear the shoes or the cape from the status screen's WEAR row; one at a time.");
    b->L->hidden[LG_ITEMS] = hidden;
}

static void page_arms(B *b, const uint8_t *page, int hide)
{
    const LegendData *d = &b->L->d;
    int level = page ? page[0x8D] : 0, bonus = page ? page[0xE4] : 0;
    text(b, "Bought at the weapon shops. Buying trades in the one you carry for half of this town's price for it. Sword damage is the base plus half your level (fight.bin 9851); you are level %d.", level);
    blank(b);
    int hidden = 0;
    for (int i = 0; i < 6; i++) {
        if (i == 5 && hide && !(page && page[0x92] == 6)) { hidden++; continue; }   /* the Enchantment sword: a treasure */
        head(b, d->arm_name[i][0] ? d->arm_name[i] : "?", "");
        row(b, "Attack", "%u + level/2", d->sword_base[i]);
        row(b, "  Now (level)", "%d a hit", legend_damage(b->L, 1, level, i + 1, bonus));
        if (i == 5) text(b, "Found in a treasure box, never sold (fight.bin 8F83).");
        else { add(b, LGL_ROW, "Price", ""); price_rows(b, page, hide, 1, i); }
        if (i == 3) text(b, "%s's shop keeps it back until you bring the %s (armrpro, shop.c).", glory_town(d), d->msg_glory_crest);
        if (i < 5 && d->arm_desc[i] && d->arm_desc[i][0]) text(b, "\"%s\"", d->arm_desc[i]);
        blank(b);
    }
    text(b, "A shield takes the blows from the side you face: what an enemy does to you by touch is halved and then divided by 2 for the first two shields, 4 for the next two and 8 for the last two, and the shield loses that much durability; at 0 it breaks (fight.bin 75E2).");
    text(b, "The %s and better stop every shot that comes at the side you face; the others only those level with your middle (fight.bin 8556).", d->arm_name[9]);
    text(b, "The weapon shop repairs a shield for half the missing durability, rounded up.");
    blank(b);
    for (int i = 0; i < 6; i++) {
        head(b, d->arm_name[6 + i][0] ? d->arm_name[6 + i] : "?", "");
        row(b, "Durability", "%u (armrpro A6BF)", d->shield_dur[i]);
        row(b, "Holy Water", "+%u", d->holy_water[i]);
        row(b, "Touch damage", "1/%d", 2 << ((i + 2) / 2));
        add(b, LGL_ROW, "Price", ""); price_rows(b, page, hide, 1, 6 + i);
        if (d->arm_desc[6 + i] && d->arm_desc[6 + i][0]) text(b, "\"%s\"", d->arm_desc[6 + i]);
        blank(b);
    }
    if (hidden) row(b, "Not found yet", "1 sword");
    b->L->hidden[LG_ARMS] = hidden;
}

static void page_spells(B *b, const uint8_t *page, int hide)
{
    const LegendData *d = &b->L->d;
    text(b, "A sage teaches a spell the first time you meet him. Each cast uses one charge of that spell; the inn refills them all, the church does once your HP is full, and so do the Elixir of Kashi (the selected spell) and the Chikara Powder (all).");
    text(b, "Select the spell on the status screen, cast with the magic key. The shapes of the seven spells are not decoded spell by spell yet.");
    blank(b);
    int hidden = 0;
    for (int i = 0; i < 7; i++) {
        int learned = page && page[0xBB + i];
        if (hide && !learned) { hidden++; continue; }
        head(b, d->spell_name[i][0] ? d->spell_name[i] : "?", learned ? "learned" : "");
        row(b, "Damage a hit", "%u (fight.bin 98BE)", d->magic_base[i]);
        if (i == 6) text(b, "It hits every enemy on the screen (fight.bin 8918).");
        int t = -1;                                             /* the sage of town id i+2 teaches spell i+1 (kenjpro) */
        for (int k = 0; k < d->ntowns; k++) if (d->town_id[k] == i + 2 && (d->town_shops[k] & (1u << 2))) t = k;
        if (i + 1 < 8 && d->sage_name[i + 1][0]) row(b, "Taught by", "%s", d->sage_name[i + 1]);
        if (t >= 0 && (!hide || legend_town_reached(b->L, page, t))) row(b, "  in", "%s", short_town(d, t));
        row(b, "Charges", "%u at start", d->stdply[0xB4 + i]);
        row(b, "  at level 8", "%u", d->level_magic[7][i]);
        row(b, "  at level 16", "%u", d->level_magic[15][i]);
        if (page && learned) row(b, "  yours now", "%u of %u", page[0xAB + i], page[0xB4 + i]);
        if (i == 2) text(b, "Agar takes 4x from it (boss_zela.c A228).");
        if (i == 2 || i == 3 || i == 6) text(b, "It hurts the dividing slimes of caverns 4 and 5 without splitting them.");
        blank(b);
    }
    if (hidden) row(b, "Not learned yet", "%d spell%s", hidden, hidden == 1 ? "" : "s");
    b->L->hidden[LG_SPELLS] = hidden;
}

static void page_towns(B *b, const uint8_t *page, int hide)
{
    const LegendData *d = &b->L->d;
    static const char *const SHOP[8] = { "King", "Princess", "Sage", "Weapons", "Potions", "Church", "Bank", "Inn" };
    text(b, "Every town's shops, from its own map. The stock is what the shop holds in a new game; a sold-out item is marked.");
    blank(b);
    int hidden = 0;
    for (int t = 0; t < d->ntowns; t++) {
        if (hide && !legend_town_reached(b->L, page, t)) { hidden++; continue; }
        int id = d->town_id[t];
        int here = page && (page[0xC4] & 0x80) && (page[0xC4] & 0x7F) == t;
        head(b, d->town_label[t], here ? "you are here" : "");
        char list[128]; list[0] = 0;
        for (int s = 0; s < 8; s++) if (d->town_shops[t] & (1u << s)) {
            size_t k = strlen(list);
            snprintf(list + k, sizeof list - k, "%s%s", k ? ", " : "", SHOP[s]);
        }
        text(b, "%s", list[0] ? list : "No shops.");
        if (id < 1 || id > LEGEND_IDS) { blank(b); continue; }
        if (d->town_shops[t] & (1u << 3)) {
            add(b, LGL_ROW, "Weapon shop", "");
            for (int i = 0; i < 12; i++) {
                int base = i < 6 ? 0xD2 : 0xDB, bit = i < 6 ? i : i - 6;
                if (!(d->stdply[base + id - 1] & (0x80 >> bit))) continue;
                int sold = page && !(page[base + id - 1] & (0x80 >> bit));
                char lab[40]; snprintf(lab, sizeof lab, "  %s", d->arm_name[i]);
                row(b, lab, "%lu G%s", (unsigned long)d->arm_price[id - 1][i], sold ? " (sold)" : "");
            }
        }
        if (d->town_shops[t] & (1u << 4)) {
            add(b, LGL_ROW, "Potion shop", "");
            for (int i = 0; i < 8; i++) {
                if (!(d->stdply[0xC9 + id - 1] & (0x80 >> i))) continue;
                int sold = page && !(page[0xC9 + id - 1] & (0x80 >> i));
                char lab[40]; snprintf(lab, sizeof lab, "  %s", d->drug_name[i]);
                row(b, lab, "%lu G%s", (unsigned long)d->drug_price[id - 1][i], sold ? " (sold)" : "");
            }
        }
        if (d->town_shops[t] & (1u << 7)) row(b, "Inn", "%u G (innapro A2D1)", d->inn_price[id - 1]);
        if (d->town_shops[t] & (1u << 7)) text(b, "  A night restores HP and every spell.");
        if (d->town_shops[t] & (1u << 5)) { row(b, "Church", "free"); text(b, "  Heals you; with full HP it restores every spell instead (churpro)."); }
        if (d->town_shops[t] & (1u << 6)) row(b, "Bank", "%u alma%s -> %u G", d->bank_in[id - 1], d->bank_in[id - 1] == 1 ? "" : "s", d->bank_out[id - 1]);
        if ((d->town_shops[t] & (1u << 2)) && id <= 8) {
            int met = page && (page[0xE5] & (0x80 >> (id - 1)));
            row(b, "Sage", "%s%s", d->sage_name[id - 1], met ? " (met)" : "");
            if (d->sage_cap[id - 1] == 0xFF) row(b, "  Levels you to", "any level");
            else row(b, "  Levels you to", "%u (kenjpro A2AC)", d->sage_cap[id - 1]);
            if (id >= 2 && id <= 8 && (!hide || (page && page[0xBB + id - 2]))) row(b, "  Teaches", "%s", d->spell_name[id - 2]);
            else if (id >= 2 && id <= 8) row(b, "  Teaches", "a spell");
            else row(b, "  Teaches", "no spell");
        }
        blank(b);
    }
    if (hidden) row(b, "Not reached yet", "%d town%s", hidden, hidden == 1 ? "" : "s");
    text(b, "Sage level-ups need this much EXP from each level: %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u (kenjpro A28C).",
         d->exp_next[0], d->exp_next[1], d->exp_next[2], d->exp_next[3], d->exp_next[4], d->exp_next[5], d->exp_next[6], d->exp_next[7],
         d->exp_next[8], d->exp_next[9], d->exp_next[10], d->exp_next[11], d->exp_next[12], d->exp_next[13], d->exp_next[14], d->exp_next[15]);
    b->L->hidden[LG_TOWNS] = hidden;
}

static void page_bosses(B *b, const uint8_t *page, int hide)
{
    const LegendData *d = &b->L->d;
    int level = page ? page[0x8D] : 0, sword = page && page[0x92] ? page[0x92] : 1, bonus = page ? page[0xE4] : 0;
    text(b, "HP, EXP and almas come from each boss's own data. A boss can be hit at most every other frame. Damage below is for your level (%d) and sword.", level);
    blank(b);
    int hidden = 0;
    for (int i = 0; i < d->nboss; i++) {
        const LegendBoss *bo = &d->boss[i];
        int beaten = legend_boss_beaten(b->L, page, i), here = boss_here(b->L, page, i);
        if (hide && !beaten && !here) { hidden++; continue; }
        head(b, bo->name[0] ? bo->name : "?", beaten ? "beaten" : here ? "you are here" : bo->ai == BOSS_MAO1 ? "appears" : "");
        if (bo->map >= 0) {
            row(b, "Where", "%s", d->map_place[bo->map][0] ? d->map_place[bo->map] : d->map_name[bo->map]);
            row(b, "  map", "%s", d->map_name[bo->map]);
        }
        if (bo->ai == BOSS_MAO1) { text(b, "%s", boss_rule(bo->ai)); blank(b); continue; }
        row(b, "HP", "%u", bo->hp);
        row(b, "Reward", "%u EXP", bo->exp);
        row(b, "", "%u almas", bo->almas);
        const char *r = boss_rule(bo->ai);
        if (r) text(b, "%s", r);
        int sw = legend_boss_hit(b->L, bo->ai, 1, level, sword, bonus, 0);
        int sww = legend_boss_hit(b->L, bo->ai, 1, level, sword, bonus, 1);
        if (sw >= 0) {
            if (sww != sw) row(b, "Your sword", "%d, weak point %d", sw, sww);
            else row(b, "Your sword", "%d a hit", sw);
        }
        char sp[256]; sp[0] = 0;
        for (int s = 0; s < 7; s++) {
            if (hide && !(page && page[0xBB + s])) continue;
            int v = legend_boss_hit(b->L, bo->ai, s + 2, level, sword, bonus, 0);
            if (v < 0) continue;
            size_t k = strlen(sp);
            snprintf(sp + k, sizeof sp - k, "%s%s %d", k ? ", " : "", d->spell_name[s], v);
        }
        if (sp[0]) text(b, "Spells a hit: %s.", sp);
        int orb = legend_boss_hit(b->L, bo->ai, 9, level, sword, bonus, 0);
        if (orb >= 0) row(b, "Magia Stone orb", "%d a hit", orb);
        if (bo->nafter) {
            char af[128]; af[0] = 0;
            for (int k = 0; k < bo->nafter; k++) {
                size_t n = strlen(af);
                snprintf(af + n, sizeof af - n, "%s%s", n ? ", " : "", bo->after[k]);
            }
            text(b, "Left in the room once it falls: %s.", af);
        }
        blank(b);
    }
    if (hidden) row(b, "Not met yet", "%d boss%s", hidden, hidden == 1 ? "" : "es");
    b->L->hidden[LG_BOSSES] = hidden;
}

static void drop_text(uint8_t id, char *out, size_t n)
{
    /* the drop id becomes item state id (type 0x70|id, fight.bin 90E6); 8FC0 pays 4 -> 1, 5 -> 10, B -> 100 almas */
    switch (id) {
    case 0: case 1: snprintf(out, n, "nothing"); break;           /* 1: the object just vanishes (90E6) */
    case 4:    snprintf(out, n, "1"); break;
    case 5:    snprintf(out, n, "10"); break;
    case 0x0B: snprintf(out, n, "100"); break;
    case 8:    snprintf(out, n, "potion"); break;
    case 9:    snprintf(out, n, "full potion"); break;
    default:   snprintf(out, n, "item %X", id); break;
    }
}

static void page_enemies(B *b, const uint8_t *page, int hide)
{
    const LegendData *d = &b->L->d;
    text(b, "From each cavern's own AI data. Coins pay almas, which a town's bank changes into gold. A kill drops one of four things at random (a down-thrust kill drops nothing). The names are the port's: the game gives none.");
    text(b, "Harmful floors cost %u, %u, %u, %u, %u ... HP a frame in caverns 1, 2, 3, 4, 5 ... (fight.bin 7516).",
         d->hazard[0], d->hazard[1], d->hazard[2], d->hazard[3], d->hazard[4]);
    blank(b);
    int hidden = 0;
    for (int c = 1; c <= 8; c++) {
        if (hide && !legend_cavern_reached(b->L, page, c)) { hidden++; continue; }
        char h[40];
        snprintf(h, sizeof h, "%s", d->cavern_place[c][0] ? d->cavern_place[c] : "Cavern");
        char v[16]; snprintf(v, sizeof v, "cavern %d", c);
        head(b, h, v);
        for (int k = 0; k < d->nenemy[c]; k++) {
            const LegendEnemy *e = &d->enemy[c][k];
            const char *nm = ENEMY_WHAT[c - 1][e->cls];
            char lab[40]; snprintf(lab, sizeof lab, "%s", nm ? nm : "?");
            row(b, lab, "");
            int hp = ENEMY_HP[c - 1][e->cls];
            if (hp < 0) row(b, "  HP", "cannot be hurt");
            else row(b, "  HP", "%d", hp);
            row(b, "  Touch damage", "%u", e->contact);
            row(b, "  EXP", "%u", e->exp);
            int none = 1;
            for (int i = 0; i < 4; i++) if (e->drop[i] > 1) none = 0;
            if (hp < 0) { /* never killed: no drop */ }
            else if (e->has_drop && none) row(b, "  Drops", "nothing");
            else if (e->has_drop) {
                char a[4][16];
                int coins = 1;
                for (int i = 0; i < 4; i++) {
                    drop_text(e->drop[i], a[i], sizeof a[i]);
                    if (e->drop[i] && e->drop[i] != 4 && e->drop[i] != 5 && e->drop[i] != 0x0B) coins = 0;
                }
                row(b, coins ? "  Almas" : "  Drops", "%s, %s, %s, %s", a[0], a[1], a[2], a[3]);
            }
            const char *r = enemy_rule(c, e->cls);
            if (r) text(b, "  %s", r);
        }
        blank(b);
    }
    if (hidden) row(b, "Not reached yet", "%d cavern%s", hidden, hidden == 1 ? "" : "s");
    b->L->hidden[LG_ENEMIES] = hidden;
}

void legend_build(Legend *L, const uint8_t *page, int hide)
{
    for (int p = 0; p < LG_PAGES; p++) { free(L->line[p]); L->line[p] = NULL; L->n[p] = 0; L->hidden[p] = 0; }
    for (int p = 0; p < LG_PAGES; p++) {
        B b = { L, p, 0 };
        if (L->d.missing[0]) text(&b, "Could not read %s from the game files; what follows is what could be.", L->d.missing);
        switch (p) {
        case LG_ITEMS:   page_items(&b, page, hide); break;
        case LG_ARMS:    page_arms(&b, page, hide); break;
        case LG_SPELLS:  page_spells(&b, page, hide); break;
        case LG_TOWNS:   page_towns(&b, page, hide); break;
        case LG_BOSSES:  page_bosses(&b, page, hide); break;
        case LG_ENEMIES: page_enemies(&b, page, hide); break;
        }
        if (hide && L->hidden[p]) text(&b, "Hide unreached is on (the Legend page): what you have not reached stays hidden.");
    }
}

int legend_count(const Legend *L, int pg) { return pg >= 0 && pg < LG_PAGES ? L->n[pg] : 0; }
const LegendLine *legend_get(const Legend *L, int pg, int i)
{
    return pg >= 0 && pg < LG_PAGES && i >= 0 && i < L->n[pg] ? &L->line[pg][i] : NULL;
}
