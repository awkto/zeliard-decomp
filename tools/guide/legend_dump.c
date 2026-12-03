/* legend_dump.c -- the field guide's exporter (tools/guide, see README.md there).
 *
 *   legend_dump GAMEDIR OUTDIR
 *
 * Reads the player's own game files through the port's legend model (port/legend.c,
 * the same code the in-game legend runs, so the guide and the legend agree) and writes
 *   OUTDIR/legend.json   every table the legend reads, the legend's six pages as it
 *                        builds them for a new game with nothing hidden, the cavern maps'
 *                        doors and items (mapview.c) and the towns' doors
 *   OUTDIR/img/NAME.png  the pictures, decoded by the port's own decoders: the status-screen
 *                        icons (itemp.grp), every cavern enemy (its AI overlay's frame table
 *                        over its ENPn bank), the map pickups, and every system map drawn from
 *                        its real tiles (mapview_raster).  RGB; 255,0,255 is "transparent".
 *
 * Everything written to OUTDIR is derived from the game's copyrighted data: it is meant for
 * a folder outside the repository and is never committed.
 *
 * legend.c is compiled into this file (not linked) so the exporter can use its tables of
 * names, starting HP and hit rules directly; the Makefile here links the rest of the port's
 * core objects without legend.o. */
#include "../../port/legend.c"
#include "status.h"
#include "gfx.h"
#include "png.h"
#include "text.h"
#include <errno.h>
#include <sys/stat.h>

static FILE *J;
static int first;                           /* a comma is due before the next value */

static void jraw(const char *s) { fputs(s, J); }
static void jsep(void) { if (!first) fputc(',', J); first = 0; }
static void jstr_v(const char *s)
{
    fputc('"', J);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', J); fputc(*p, J); }
        else if (*p < 0x20 || *p >= 0x7F) fprintf(J, "\\u%04x", *p);
        else fputc(*p, J);
    }
    fputc('"', J);
}
static void key(const char *k) { jsep(); jstr_v(k); fputc(':', J); first = 1; }
static void kint(const char *k, long v) { key(k); fprintf(J, "%ld", v); first = 0; }
static void kstr(const char *k, const char *v) { key(k); jstr_v(v); first = 0; }
static void obj(void) { jsep(); jraw("{"); first = 1; }
static void obj_end(void) { jraw("}"); first = 0; }
static void arr(void) { jsep(); jraw("["); first = 1; }
static void arr_end(void) { jraw("]"); first = 0; }
static void vint(long v) { jsep(); fprintf(J, "%ld", v); }
static void vstr(const char *s) { jsep(); jstr_v(s); }
static void karr(const char *k) { key(k); jraw("["); first = 1; }

/* ------------------------------------------------------------- pictures */
static char OUT[1024];
#define KEY_R 255
#define KEY_G 0
#define KEY_B 255
#define NONE 0xFFFF                     /* "not drawn" in the 16-bit canvases below */

static int save_canvas(const char *name, const uint16_t *px, int w, int h)
{
    uint8_t *rgb = malloc((size_t)w * h * 3);
    if (!rgb) return -1;
    for (int i = 0; i < w * h; i++) {
        if (px[i] == NONE) { rgb[3 * i] = KEY_R; rgb[3 * i + 1] = KEY_G; rgb[3 * i + 2] = KEY_B; }
        else memcpy(rgb + 3 * i, PAL_RGB[px[i] & 63], 3);
    }
    char path[1200];
    snprintf(path, sizeof path, "%s/img/%s.png", OUT, name);
    int r = png_write_rgb(path, rgb, w, h);
    free(rgb);
    return r;
}

/* a region of a 320x200 indexed framebuffer, as drawn by the status screen's blitters */
static uint8_t FB[TEXT_W * TEXT_H];
static int save_fb(const char *name, int x, int y, int w, int h)
{
    uint16_t *px = malloc((size_t)w * h * sizeof *px);
    if (!px) return -1;
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++) px[r * w + c] = FB[(y + r) * TEXT_W + x + c];
    int ret = save_canvas(name, px, w, h);
    free(px);
    return ret;
}

static void icons(const char *dir)
{
    ItemPics p;
    if (itemp_load(&p, dir)) { fprintf(stderr, "legend_dump: itemp.grp not readable\n"); return; }
    char nm[64];
    for (int i = 0; i < 6; i++) {                            /* the swords: 20x18 (video_mcga 254C) */
        memset(FB, 0, sizeof FB);
        itemp_sword(FB, &p, i, 1, 8);
        snprintf(nm, sizeof nm, "sword%d", i); save_fb(nm, 8, 8, 20, 18);
    }
    static const struct { int sec, n; const char *name; } S[] = {
        { 1, 6, "shield" }, { 2, 3, "crest" }, { 3, 7, "magic" }, { 4, 2, "key" }, { 5, 8, "potion" }, { 6, 5, "worn" } };
    for (size_t s = 0; s < sizeof S / sizeof S[0]; s++)
        for (int i = 0; i < S[s].n; i++) {                   /* 16x16 at x4*4+2 (video_mcga 2748) */
            memset(FB, 0, sizeof FB);
            itemp_icon(FB, &p, S[s].sec, i, 2, 8);
            snprintf(nm, sizeof nm, "%s%d", S[s].name, i); save_fb(nm, 10, 8, 16, 16);
        }
    itemp_free(&p);
}

/* one 2x2-cell object frame {pal, TL, TR, BL, BR} into a canvas at (x, y); returns the cells drawn */
static int put_frame(uint16_t *px, int w, int h, const EnemyGfx *eg, const uint8_t *fr, int x, int y)
{
    if (!fr) return 0;
    int pal = fr[0] % 5, n = 0;
    for (int k = 0; k < 4; k++) {
        int cell = fr[1 + k];
        if (!cell || cell >= eg->ncells) continue;
        const Cell2R *c = &eg->cell[cell];
        int cx = x + (k & 1) * 8, cy = y + (k >> 1) * 8;
        for (int r = 0; r < 8; r++)
            for (int q = 0; q < 8; q++) {
                if (!c->mask[r][q]) continue;
                int xx = cx + q, yy = cy + r;
                if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                px[yy * w + xx] = PAL2BPP[pal][c->idx[r][q]];
            }
        n++;
    }
    return n;
}

static int frame_cells(const uint8_t *fr, const EnemyGfx *eg)
{
    int n = 0;
    if (fr) for (int k = 0; k < 4; k++) if (fr[1 + k] && fr[1 + k] < eg->ncells) n++;
    return n;
}

/* the first phase of `type` that draws something (the tall ghost's phase 0 is empty) */
static int good_phase(const AiOverlay *o, const EnemyGfx *eg, int type, int right)
{
    for (int ph = 0; ph < 16; ph++)
        if (frame_cells(ai_frame(o, (uint8_t)type, right ? 0x80 : 0, (uint8_t)ph), eg)) return ph;
    return -1;
}

/* is class k the upper half of a tall (2x4) enemy?  legend.c names those "Tall ..." (docs/ENEMIES.md:
 * "class n upper, n+1 lower"); the lower half has no name and no HP of its own there */
static int tall_upper(int cav, int k)
{
    const char *nm = ENEMY_WHAT[cav - 1][k];
    return k + 1 < 8 && nm && !strncmp(nm, "Tall", 4) && !ENEMY_WHAT[cav - 1][k + 1];
}

static int enemy_pic(const char *name, const AiOverlay *o, const EnemyGfx *eg, int cav, int k)
{
    int tall = tall_upper(cav, k), h = tall ? 32 : 16, w = 16;
    uint16_t px[16 * 32];
    for (int i = 0; i < w * h; i++) px[i] = NONE;
    int ph = good_phase(o, eg, k, 0);
    if (ph < 0) return 0;
    int n = put_frame(px, w, h, eg, ai_frame(o, (uint8_t)k, 0, (uint8_t)ph), 0, 0);
    if (tall) {
        int ph2 = good_phase(o, eg, k + 1, 0);
        int use = frame_cells(ai_frame(o, (uint8_t)(k + 1), 0, (uint8_t)ph), eg) ? ph : ph2;   /* the upper copies its phase into the lower */
        if (use >= 0) n += put_frame(px, w, h, eg, ai_frame(o, (uint8_t)(k + 1), 0, (uint8_t)use), 0, 16);
    }
    if (!n) return 0;
    save_canvas(name, px, w, h);
    return h;
}

/* --------------------------------------------------------------- export */
static Legend LG;

static void dump_pages(void)
{
    karr("pages");
    for (int p = 0; p < LG_PAGES; p++) {
        obj();
        kstr("title", legend_title(p));
        karr("lines");
        for (int i = 0; i < legend_count(&LG, p); i++) {
            const LegendLine *ln = legend_get(&LG, p, i);
            arr(); vint(ln->kind); vstr(ln->label); vstr(ln->value); arr_end();
        }
        arr_end();
        obj_end();
    }
    arr_end();
}

static void u16s(const char *k, const uint16_t *v, int n) { karr(k); for (int i = 0; i < n; i++) vint(v[i]); arr_end(); }
static void u8s(const char *k, const uint8_t *v, int n) { karr(k); for (int i = 0; i < n; i++) vint(v[i]); arr_end(); }

static void dump_tables(void)
{
    const LegendData *d = &LG.d;
    kstr("missing", d->missing);
    karr("arms");
    for (int i = 0; i < 12; i++) {
        obj();
        kstr("name", d->arm_name[i]); kstr("desc", d->arm_desc[i] ? d->arm_desc[i] : "");
        karr("price"); for (int t = 0; t < LEGEND_IDS; t++) vint((long)d->arm_price[t][i]); arr_end();
        obj_end();
    }
    arr_end();
    u16s("shield_dur", d->shield_dur, 6);
    karr("drugs");
    for (int i = 0; i < 8; i++) {
        obj();
        kstr("name", d->drug_name[i]); kstr("desc", d->drug_desc[i] ? d->drug_desc[i] : "");
        karr("price"); for (int t = 0; t < LEGEND_IDS; t++) vint((long)d->drug_price[t][i]); arr_end();
        obj_end();
    }
    arr_end();
    u16s("inn_price", d->inn_price, LEGEND_IDS);
    u8s("bank_in", d->bank_in, LEGEND_IDS); u8s("bank_out", d->bank_out, LEGEND_IDS);
    karr("sage_name"); for (int i = 0; i < 8; i++) vstr(d->sage_name[i]); arr_end();
    u8s("sage_cap", d->sage_cap, 8);
    u16s("level_hp", d->level_hp, 16);
    karr("level_magic"); for (int l = 0; l < 16; l++) { arr(); for (int i = 0; i < 7; i++) vint(d->level_magic[l][i]); arr_end(); } arr_end();
    u16s("exp_next", d->exp_next, 16);
    karr("spell_name"); for (int i = 0; i < 7; i++) vstr(d->spell_name[i]); arr_end();
    karr("worn_name"); for (int i = 1; i < 6; i++) vstr(d->worn_name[i]); arr_end();
    u16s("holy_water", d->holy_water, 6);
    u8s("sword_base", d->sword_base, 6);
    u8s("magic_base", d->magic_base, 7);
    u8s("hazard", d->hazard, 9);
    kstr("msg_key", d->msg_key); kstr("msg_lion", d->msg_lion);
    kstr("msg_hero_crest", d->msg_hero_crest); kstr("msg_glory_crest", d->msg_glory_crest);
    u8s("stdply", d->stdply, 256);
    /* sword damage a hit by level (legend_damage = fight.bin 9851 as combat.c ports it) */
    karr("sword_damage");
    for (int s = 1; s <= 6; s++) { arr(); for (int l = 0; l <= 16; l++) vint(legend_damage(&LG, 1, l, s, 0)); arr_end(); }
    arr_end();
    karr("orb_damage"); for (int l = 0; l <= 16; l++) vint(legend_damage(&LG, 9, l, 1, 0)); arr_end();
}

static void dump_towns(const char *dir)
{
    const LegendData *d = &LG.d;
    static TownMap tm;
    static const struct { int ovl; unsigned label; } SL[8] = {
        {10, 0xA41A}, {11, 0xA245}, {17, 0}, {12, 0xACAE}, {15, 0xA81C}, {14, 0xA2A6}, {13, 0xA8EE}, {16, 0xA2EB} };
    karr("shop_label");                                         /* the HUD label each shop overlay shows */
    for (int s = 0; s < 8; s++) {
        char lab[48] = "";
        size_t len;
        uint8_t *img = SL[s].label ? sar_load(dir, 1, SL[s].ovl, 1, &len) : NULL;
        if (img) {
            size_t left;
            const uint8_t *p = rdp(img, len, 0xA000, SL[s].label, &left);
            if (p && left > 4) legend_plain(p + 4, p[3] < left - 4 ? p[3] : left - 4, lab, sizeof lab);
            free(img);
        }
        vstr(lab);
    }
    arr_end();
    karr("towns");
    for (int t = 0; t < d->ntowns; t++) {
        obj();
        kint("index", t); kstr("label", d->town_label[t]); kint("id", d->town_id[t]); kint("shops", d->town_shops[t]);
        memset(&tm, 0, sizeof tm);
        if (!town_load_map(&tm, dir, t)) {
            kint("width", tm.width); kint("start_col", tm.start_col); kint("underground", tm.town_flags & 1);
            karr("doors"); for (int i = 0; i < tm.ndoors; i++) { obj(); kint("col", tm.doors[i].col); kint("dest", tm.doors[i].dest); obj_end(); } arr_end();
            karr("caves"); for (int i = 0; i < tm.ncaves; i++) { obj(); kint("col", tm.caves[i].col); kint("row", tm.caves[i].row); kint("side", tm.caves[i].side); kint("map", tm.caves[i].map); obj_end(); } arr_end();
            karr("exits"); for (int i = 0; i < tm.nexits; i++) { obj(); kint("flags", tm.exits[i].flags); kint("dest", tm.exits[i].dest); obj_end(); } arr_end();
            town_free_map(&tm);
        }
        obj_end();
    }
    arr_end();
}

static void dump_maps(const char *dir)
{
    const LegendData *d = &LG.d;
    MapViewWorld *w = calloc(1, sizeof *w);
    if (!w || !mapview_world_load(w, dir)) { fprintf(stderr, "legend_dump: the system maps did not load\n"); free(w); return; }
    static Map m;
    static Tileset ts;
    static MapViewDoorLabel lab[MAPVIEW_MAX_DOORS];
    static MapViewItem it[MAPVIEW_MAX_ITEMS];
    uint32_t *ras = malloc((size_t)MAP_MAX_WIDTH * 8 * MAP_ROWS * 8 * 4);
    karr("maps");
    for (int i = 0; i < LEGEND_MAPS; i++) {
        obj();
        kint("index", i); kstr("name", d->map_name[i]); kstr("place", d->map_place[i]);
        kint("cavern", d->map_cavern[i]); kint("ai", d->map_ai[i]);
        const MapViewInfo *in = &w->m[i];
        kint("boss_room", in->ok ? in->boss_room : 0);
        memset(&m, 0, sizeof m);
        if (!map_load_system(&m, dir, i)) {
            kint("width", m.width); kint("tileset", m.tileset); kint("enemies", m.enemies);
            kint("start_col", m.start_col); kint("start_row", m.start_row);
            if (ras && !gfx_load_tileset(&ts, dir, m.tileset) && !mapview_raster(ras, &m, &ts)) {
                int W = m.width * 8, H = MAP_ROWS * 8;
                uint8_t *rgb = malloc((size_t)W * H * 3);
                if (rgb) {
                    for (int p = 0; p < W * H; p++) { rgb[3 * p] = (uint8_t)(ras[p] >> 16); rgb[3 * p + 1] = (uint8_t)(ras[p] >> 8); rgb[3 * p + 2] = (uint8_t)ras[p]; }
                    char path[1200]; snprintf(path, sizeof path, "%s/img/map%02d.png", OUT, i);
                    if (!png_write_rgb(path, rgb, W, H)) kstr("img", path + strlen(OUT) + 1);
                    free(rgb);
                }
            }
        }
        map_free(&m);
        if (in->ok) {
            mapview_door_labels(w, i, lab);
            karr("doors");
            for (int k = 0; k < in->ndoors; k++) {
                const Door *dr = &in->doors[k];
                obj();
                kint("col", dr->col); kint("row", dr->row); kint("dest_map", dr->dest_map);
                kint("dest_col", dr->dest_col); kint("dest_row", dr->dest_row);
                kint("locked", !(dr->letter & 0x80)); kint("kind", lab[k].kind); kint("pmap", lab[k].pmap);
                kstr("label", lab[k].text);
                obj_end();
            }
            arr_end();
            int n = mapview_items(in, NULL, 0, NULL, it, MAPVIEW_MAX_ITEMS);
            karr("items");
            for (int k = 0; k < n; k++) { obj(); kint("kind", it[k].kind); kint("col", it[k].col); kint("row", it[k].row); kstr("label", it[k].label); obj_end(); }
            arr_end();
        }
        obj_end();
    }
    arr_end();
    free(ras);
    free(w);
}

/* cavern enemies with their pictures, and the map pickups drawn from cavern 1's overlay */
static void dump_caverns(const char *dir)
{
    const LegendData *d = &LG.d;
    static Map m;
    static EnemyGfx eg;
    int pick_done[15] = {0};
    karr("caverns");
    for (int c = 1; c <= 8; c++) {
        int ai = -1, enp = -1;
        for (int i = 0; i < LEGEND_MAPS && ai < 0; i++) {
            if (d->map_cavern[i] != c || boss_overlay_p(d->map_ai[i])) continue;
            memset(&m, 0, sizeof m);
            if (!map_load_system(&m, dir, i)) { ai = m.ai; enp = m.enemies; }
            map_free(&m);
        }
        obj();
        kint("cavern", c); kstr("place", d->cavern_place[c]); kint("ai", ai); kint("enp", enp);
        AiOverlay o;
        int have = ai >= 0 && !ai_load(&o, dir, ai) && !gfx_load_enemy_cells(&eg, dir, enp);
        karr("enemies");
        for (int k = 0; k < d->nenemy[c]; k++) {
            const LegendEnemy *e = &d->enemy[c][k];
            obj();
            kint("cls", e->cls); kint("count", e->count); kint("exp", e->exp); kint("contact", e->contact);
            kstr("name", ENEMY_WHAT[c - 1][e->cls] ? ENEMY_WHAT[c - 1][e->cls] : "");
            kint("hp", ENEMY_HP[c - 1][e->cls]);
            kint("tall", tall_upper(c, e->cls));
            karr("drop"); if (e->has_drop) for (int i = 0; i < 4; i++) vint(e->drop[i]); arr_end();
            karr("drop_text");
            if (e->has_drop) for (int i = 0; i < 4; i++) { char t[16]; drop_text(e->drop[i], t, sizeof t); vstr(t); }
            arr_end();
            const char *r = enemy_rule(c, e->cls);
            kstr("rule", r ? r : "");
            if (have) {
                char nm[32]; snprintf(nm, sizeof nm, "enemy%d_%d", c, e->cls);
                if (enemy_pic(nm, &o, &eg, c, e->cls)) kstr("img", nm);
            }
            obj_end();
        }
        arr_end();
        if (have) {                     /* the pickups (item states 0x10..0x1E), each from the first cavern that draws it */
            karr("pickups");
            for (int st = 0x10; st <= 0x1E; st++) {
                if (pick_done[st - 0x10]) continue;
                uint16_t px[16 * 16];
                for (int i = 0; i < 256; i++) px[i] = NONE;
                int ph = good_phase(&o, &eg, st, 0);
                if (ph < 0 || !put_frame(px, 16, 16, &eg, ai_frame(&o, (uint8_t)st, 0, (uint8_t)ph), 0, 0)) continue;
                char nm[32]; snprintf(nm, sizeof nm, "pickup%02X", st);
                save_canvas(nm, px, 16, 16);
                pick_done[st - 0x10] = 1;
                obj(); kint("state", st); kstr("img", nm); obj_end();
            }
            arr_end();
        }
        if (have) ai_unload(&o);
        obj_end();
    }
    arr_end();
}

static void dump_bosses(void)
{
    const LegendData *d = &LG.d;
    karr("bosses");
    for (int i = 0; i < d->nboss; i++) {
        const LegendBoss *b = &d->boss[i];
        obj();
        kint("ai", b->ai); kstr("name", b->name); kint("map", b->map);
        kint("hp", b->hp); kint("exp", b->exp); kint("almas", b->almas);
        const char *r = boss_rule(b->ai);
        kstr("rule", r ? r : "");
        karr("after"); for (int k = 0; k < b->nafter; k++) vstr(b->after[k]); arr_end();
        /* hits[level 0..16][src] {plain, weak}: src 0..5 = the six swords, 6..12 = the spells, 13 = an orb */
        karr("hits");
        for (int l = 0; l <= 16; l++) {
            arr();
            for (int s = 0; s < 14; s++) {
                int src = s < 6 ? 1 : s < 13 ? s - 4 : 9, sw = s < 6 ? s + 1 : 1;
                arr(); vint(legend_boss_hit(&LG, b->ai, src, l, sw, 0, 0)); vint(legend_boss_hit(&LG, b->ai, src, l, sw, 0, 1)); arr_end();
            }
            arr_end();
        }
        arr_end();
        obj_end();
    }
    arr_end();
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s GAMEDIR OUTDIR\n", argv[0]); return 2; }
    const char *dir = argv[1];
    snprintf(OUT, sizeof OUT, "%s", argv[2]);
    char p[1100];
    mkdir(OUT, 0755);
    snprintf(p, sizeof p, "%s/img", OUT);
    if (mkdir(p, 0755) && errno != EEXIST) { perror(p); return 1; }
    gfx_pal_init();
    if (legend_load(&LG, dir)) fprintf(stderr, "legend_dump: could not read %s\n", LG.d.missing);
    legend_build(&LG, NULL, 0);
    snprintf(p, sizeof p, "%s/legend.json", OUT);
    J = fopen(p, "w");
    if (!J) { perror(p); return 1; }
    first = 1;
    obj();
    dump_tables();
    dump_pages();
    dump_towns(dir);
    dump_maps(dir);
    dump_caverns(dir);
    dump_bosses();
    icons(dir);
    obj_end();
    fputc('\n', J);
    fclose(J);
    legend_free(&LG);
    return 0;
}
