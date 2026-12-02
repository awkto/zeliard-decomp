/* test_legend.c -- the legend / compendium (#149, port/legend.c): the text helpers, every
 * table it reads out of the game files against the port's own constants and the shop code
 * that reads the same tables, the spoiler rule on hand-made records, the pages it builds
 * (line widths, what "Hide unreached" leaves out) and the pages through the menu model (the
 * Legend row, the L page, Left / Right from heading to heading).  SDL-free; part of `make test`.
 *
 *   test_legend [DIR]                    the checks (DIR = the game folder, default ../zeliard)
 *   test_legend DIR --dump [all]         print every page (hidden entries too with `all`) */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "legend.h"
#include "menu.h"
#include "menufont.h"
#include "enemy.h"
#include "boss.h"
#include "shop.h"
#include "status.h"
#include "player.h"
#include "town.h"
#include "text.h"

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

static Legend LG;
static Game G;

static void t_text(void)
{
    printf("text            ");
    char out[64];
    legend_plain((const uint8_t *)"It\\s a sword./A good one.\x11\x0c\xff", 64, out, sizeof out);
    ck(!strcmp(out, "It's a sword. A good one."), "plain: apostrophe, '/' a space, ends at 0x11 (%s)", out);
    legend_plain((const uint8_t *)"abcdef", 3, out, sizeof out);
    ck(!strcmp(out, "abc"), "plain: stops at max");
    legend_plain((const uint8_t *)"abcdef", 6, out, 4);
    ck(!strcmp(out, "abc"), "plain: stops at the buffer");
    char w[8][LEGEND_TEXT];
    int n = legend_wrap("one two three four five six", 9, w, 8);
    ck(n == 4 && !strcmp(w[0], "one two") && !strcmp(w[1], "three") && !strcmp(w[2], "four five") && !strcmp(w[3], "six"), "wrap at word boundaries (%d)", n);
    n = legend_wrap("abcdefghijkl mn", 5, w, 8);
    ck(n == 3 && !strcmp(w[0], "abcde") && !strcmp(w[1], "fghij") && !strcmp(w[2], "kl mn"), "a word longer than a line is cut (%d)", n);
    ck(legend_wrap("", 9, w, 8) == 0 && legend_wrap("   ", 9, w, 8) == 0, "nothing to wrap");
    ck(legend_wrap("a b c d e f", 1, w, 3) == 3, "at most max lines");
    ck(LEGEND_TEXT == MENU_TEXT, "a legend line fits a menu row's text");
    ck(!strcmp(legend_title(LG_ITEMS), "Items") && !strcmp(legend_title(LG_ENEMIES), "Enemies") && !strcmp(legend_title(99), ""),
       "page titles");
}

/* the tables against the port's constants and code (the port reads the same bytes elsewhere) */
static void t_tables(const char *dir)
{
    printf("tables          ");
    const LegendData *d = &LG.d;
    ck(d->ok && !d->missing[0], "every table loaded (%s)", d->missing);
    for (int i = 0; i < 7; i++) ck(!strcmp(d->spell_name[i], MAGIC_NAME[i]), "spell %d name %s = status.c's", i, d->spell_name[i]);
    for (int i = 0; i < 6; i++) ck(d->holy_water[i] == HOLY_WATER[i], "Holy Water %d", i);
    for (int i = 0; i < 6; i++) ck(d->shield_dur[i] == SHIELD_HP[i], "shield %d durability %u = armr A6BF", i, d->shield_dur[i]);
    for (int i = 0; i < 8; i++) ck(d->sage_cap[i] == SAGE_MAX_LEVEL[i], "sage %d level cap", i);
    for (int i = 0; i < 16; i++) ck(d->exp_next[i] == EXP_NEXT[i], "EXP_NEXT[%d]", i);
    ck(!strcmp(d->arm_name[0], "Training sword") && !strcmp(d->arm_name[3], "Knight's sword") && !strcmp(d->arm_name[11], "Titanium Shield"),
       "weapon names from armrpro AD05 (%s / %s)", d->arm_name[3], d->arm_name[11]);
    ck(!strcmp(d->drug_name[0], "Ken'ko Potion") && !strcmp(d->drug_name[7], "Kioku Feather"), "potion names from drugpro B08A");
    ck(!strcmp(d->worn_name[1], "Feruza shoes") && !strcmp(d->worn_name[5], "Asbestos cape"), "worn items from select.bin AAF3 (%s)", d->worn_name[5]);
    ck(!strcmp(d->msg_key, "Key") && !strcmp(d->msg_lion, "Lion's head Key") && !strcmp(d->msg_hero_crest, "Hero's Crest")
       && !strcmp(d->msg_glory_crest, "Glory Crest"), "key items from fight.bin's messages (%s / %s)", d->msg_lion, d->msg_hero_crest);
    ck(!strcmp(d->sage_name[0], "Sage Marid") && !strcmp(d->sage_name[7], "Sage Indihar"), "sage names from kenjpro ACBD (%s)", d->sage_name[0]);
    ck(d->arm_desc[0] && !strncmp(d->arm_desc[0], "Well, I'd say this sword", 24), "the shopkeeper's description, plain text");
    ck(d->drug_desc[7] && strstr(d->drug_desc[7], "last wise man") && !strchr(d->drug_desc[7], '\\'), "the feather's description");
    /* the damage tables: legend_damage against combat.c's damage_for_source */
    int same = 1;
    for (int lv = 0; lv < 20 && same; lv += 3)
        for (int sw = 1; sw <= 6; sw++)
            for (int bo = 0; bo < 3; bo++)
                for (int src = 0; src <= 9; src++) {
                    G.level = (uint8_t)lv; G.sword = (uint8_t)sw; G.attack_bonus = (uint8_t)bo; G.attack_type = 0;
                    if (legend_damage(&LG, src, lv, sw, bo) != damage_for_source(&G, (uint8_t)src)) {
                        same = 0; printf("  [src %d lv %d sw %d bonus %d] ", src, lv, sw, bo);
                    }
                }
    ck(same, "fight.bin 98B8 / 98BE read here = combat.c's damage_for_source for every source");
    ck(d->hazard[0] == 1 && d->hazard[3] == 8 && d->hazard[8] == 20, "fight.bin 7516 hazard damage");
    /* prices: the same tables the shop loads (shop_open on a town of each id) */
    int ok = 1, shops = 0;
    static Town T;
    static TownMap TM;
    static TextFont F;
    text_load_font(&F, dir);
    for (int t = 0; t < d->ntowns; t++) {
        int id = d->town_id[t];
        if (id < 1 || id > LEGEND_IDS) continue;
        for (int dest = SHOP_ARMOUR; dest <= SHOP_DRUG; dest++) {
            if (!(d->town_shops[t] & (1u << dest))) continue;
            memset(&T, 0, sizeof T); memset(&TM, 0, sizeof TM);
            if (town_load_map(&TM, dir, t)) { ok = 0; continue; }
            T.map = &TM; T.g = &G; T.dir = dir; T.font = &F;
            player_load_stdply(&G, dir);
            static Shop S;
            if (shop_open(&S, &T, dest) == 0) {
                shops++;
                for (int i = 0; i < (dest == SHOP_ARMOUR ? 12 : 8); i++) {
                    uint32_t want = shop_price(&S, i), got = dest == SHOP_ARMOUR ? d->arm_price[id - 1][i] : d->drug_price[id - 1][i];
                    if (want != got) { ok = 0; printf("  [town %d shop %d item %d: %u vs %u] ", t, dest, i, (unsigned)got, (unsigned)want); }
                }
                shop_close(&S);
            } else ok = 0;
            town_free_map(&TM);
        }
    }
    ck(ok && shops >= 14, "every weapon / potion price = what shop.c loads in that town (%d shops)", shops);
    ck(d->arm_price[0][0] == 400 && d->arm_price[0][4] == 90000 && d->drug_price[8][0] == 2, "spot prices (docs/TOWN.md)");
    ck(d->inn_price[1] == 30 && d->inn_price[7] == 400, "inn prices (innapro A2D1)");
    ck(d->bank_in[6] == 4 && d->bank_out[6] == 2 && d->bank_in[0] == 1 && d->bank_out[0] == 6, "bank rates (bankpro A8FA)");
    ck(!memcmp(d->stdply, G.page, 0xE9), "STDPLY.BIN");
    ck(d->level_hp[0] == 120 && d->level_hp[15] == 800, "kenjpro A380 HP by level (%u .. %u)", d->level_hp[0], d->level_hp[15]);
    /* the towns */
    ck(d->ntowns == 10 && d->town_id[0] == 1 && d->town_id[1] == 1 && d->town_id[9] == 9, "ten town maps, the castle and Muralla share id 1");
    ck(!strcmp(d->town_label[1], "Muralla Town"), "the town's own label (%s)", d->town_label[1]);
    ck((d->town_shops[0] & 3) == 3 && !(d->town_shops[0] & (1u << 3)), "the castle: the king and the princess, no weapon shop");
    int sages = 0;
    for (int t = 0; t < d->ntowns; t++) if (d->town_shops[t] & (1u << SHOP_SAGE)) sages++;
    ck(sages == 8, "eight sages (%d)", sages);
    /* the bosses */
    static const struct { int ai; const char *name; unsigned hp, exp, almas; } BO[] = {
        { BOSS_CRAB, "Cangrejo", 150, 120, 150 }, { BOSS_TAKO, "Pulpo", 250, 200, 200 }, { BOSS_TORI, "Pollo", 500, 500, 500 },
        { BOSS_ZELA, "Agar", 500, 1000, 600 }, { BOSS_MEDA, "Vista", 700, 3000, 800 }, { BOSS_LEGA, "Tarso", 640, 6000, 1500 },
        { BOSS_ZEL2, "Paguro", 600, 3000, 1600 }, { BOSS_DRGN, "Dragon", 800, 12000, 2500 }, { BOSS_AKMA, "Alguien", 800, 30000, 3800 },
        { BOSS_MAO2, "Jashiin", 800, 10000, 0 },
    };
    ck(d->nboss == 11, "eleven boss overlays in the system maps (%d)", d->nboss);
    for (int k = 0; k < (int)(sizeof BO / sizeof BO[0]); k++) {
        int f = -1;
        for (int i = 0; i < d->nboss; i++) if (d->boss[i].ai == BO[k].ai) f = i;
        if (f < 0) { ck(0, "boss %s found", BO[k].name); continue; }
        const LegendBoss *b = &d->boss[f];
        ck(!strcmp(b->name, BO[k].name) && b->hp == BO[k].hp && b->exp == BO[k].exp && b->almas == BO[k].almas,
           "%s: name, HP, EXP, almas from [A002] (%s %u %u %u)", BO[k].name, b->name, b->hp, b->exp, b->almas);
        ck(b->map >= 0 && (b->nflag > 0 || BO[k].ai == BOSS_MAO2), "%s: its room and its beaten flag (%d)", BO[k].name, b->nflag);
    }
    ck(d->boss[0].ai == BOSS_CRAB && d->boss[d->nboss - 1].ai == BOSS_MAO2, "the bosses in the order they are met");
    /* the enemies */
    ck(d->nenemy[1] == 4 && d->enemy[1][2].cls == 2 && d->enemy[1][2].exp == 5 && d->enemy[1][2].contact == 15,
       "cavern 1: four classes, the frog EXP 5 / contact 15 (eai1 A008 / A010)");
    ck(d->enemy[1][0].has_drop && d->enemy[1][0].drop[0] == 5 && d->enemy[1][0].drop[1] == 4 && d->enemy[1][0].drop[3] == 0,
       "the bat's drops {10, 1, 1, -} (A24C)");
    int c8 = 1;
    for (int k = 0; k < d->nenemy[8]; k++) if (d->enemy[8][k].exp != 255) c8 = 0;
    ck(c8 && d->nenemy[8] == 4, "cavern 8: every class 255 EXP (%d classes)", d->nenemy[8]);
    int noone = 1;
    for (int c = 1; c <= 8; c++) for (int k = 0; k < d->nenemy[c]; k++) if (c == 2 && d->enemy[c][k].cls == 5) noone = 0;
    ck(noone, "the unused red bird (cavern 2 class 5) is placed in no map, so not listed");
    ck(!strncmp(d->cavern_place[1], "Cavern of ", 10), "the caverns' own place labels (%s)", d->cavern_place[1]);
}

static void t_damage(void)
{
    printf("boss damage     ");
    /* Training sword at level 0: 1 a hit */
    ck(legend_boss_hit(&LG, BOSS_CRAB, 1, 0, 1, 0, 0) == 4 && legend_boss_hit(&LG, BOSS_CRAB, 1, 0, 1, 0, 1) == 8, "Cangrejo x4, weak x8");
    ck(legend_boss_hit(&LG, BOSS_TORI, 1, 0, 1, 0, 1) == 8, "Pollo's head x8");
    ck(legend_boss_hit(&LG, BOSS_ZELA, 4, 0, 1, 0, 0) == 16 && legend_boss_hit(&LG, BOSS_ZELA, 3, 0, 1, 0, 0) == 2, "Agar: Fuego 8/2*4, Saeta 4/2");
    ck(legend_boss_hit(&LG, BOSS_ZEL2, 4, 0, 1, 0, 0) == 4, "Paguro: no Fuego bonus");
    ck(legend_boss_hit(&LG, BOSS_MEDA, 1, 0, 4, 0, 0) == 32 && legend_boss_hit(&LG, BOSS_MEDA, 1, 0, 3, 0, 0) == 0,
       "Vista: Knight's sword 8/8*32, the Spirit sword 4/8 = 0");
    ck(legend_boss_hit(&LG, BOSS_LEGA, 1, 2, 2, 0, 0) == 6 && legend_boss_hit(&LG, BOSS_LEGA, 9, 2, 2, 0, 0) == 12, "Tarso: sword x2, orb x1");
    ck(legend_boss_hit(&LG, BOSS_DRGN, 8, 0, 1, 0, 1) == 62, "Dragon: Guerra 255/2/4*2 on the head");
    ck(legend_boss_hit(&LG, BOSS_MAO2, 1, 0, 5, 0, 0) == 16 && legend_boss_hit(&LG, BOSS_MAO2, 8, 0, 5, 0, 0) == 63, "Jashiin: sword /2, the rest /4");
    ck(legend_boss_hit(&LG, BOSS_AKMA, 5, 0, 1, 0, 0) == 16 && legend_boss_hit(&LG, 0, 1, 0, 1, 0, 0) == -1, "Alguien as is; an unknown overlay");
}

static int find_boss(int ai)
{
    for (int i = 0; i < LG.d.nboss; i++) if (LG.d.boss[i].ai == ai) return i;
    return -1;
}

static int page_has(int pg, const char *s)
{
    for (int i = 0; i < legend_count(&LG, pg); i++) {
        const LegendLine *l = legend_get(&LG, pg, i);
        if (strstr(l->label, s) || strstr(l->value, s)) return 1;
    }
    return 0;
}

static void t_spoilers(void)
{
    printf("spoilers        ");
    const LegendData *d = &LG.d;
    uint8_t pg[256];
    memcpy(pg, d->stdply, 256);
    ck(legend_town_reached(&LG, pg, 0) && legend_town_reached(&LG, pg, 1) && !legend_town_reached(&LG, pg, 2), "a new game: the castle and Muralla");
    ck(!legend_town_reached(&LG, NULL, 2) && legend_town_reached(&LG, NULL, 1), "no record: the start towns only");
    int t2 = -1;
    for (int t = 2; t < d->ntowns; t++) if (d->town_id[t] == 2) t2 = t;
    pg[0xE5] |= 0x40;                                       /* the second sage met */
    ck(t2 >= 0 && legend_town_reached(&LG, pg, t2), "its sage met: the town is reached");
    memcpy(pg, d->stdply, 256);
    pg[0xC4] = (uint8_t)(0x80 | 9);
    ck(legend_town_reached(&LG, pg, 9) && !legend_town_reached(&LG, pg, 8), "the town the hero is in");
    memcpy(pg, d->stdply, 256);
    int t5 = -1;
    for (int t = 0; t < d->ntowns; t++) if (d->town_id[t] == 5) t5 = t;
    pg[0xD2 + 4] ^= (uint8_t)(pg[0xD2 + 4] & -pg[0xD2 + 4]);   /* a sword of id 5's stock bought */
    ck(t5 >= 0 && legend_town_reached(&LG, pg, t5), "a sword bought there: the town is reached");
    memcpy(pg, d->stdply, 256);
    int cr = find_boss(BOSS_CRAB), tk = find_boss(BOSS_TAKO);
    ck(!legend_boss_beaten(&LG, pg, cr) && !legend_cavern_reached(&LG, pg, 2) && legend_cavern_reached(&LG, pg, 1), "a new game: nothing beaten, cavern 1");
    const LegendBoss *b = &d->boss[cr];
    for (int k = 0; k < b->nflag; k++) pg[b->flag_addr[k]] |= b->flag_val[k];
    ck(legend_boss_beaten(&LG, pg, cr) && !legend_boss_beaten(&LG, pg, tk) && legend_cavern_reached(&LG, pg, 2) && !legend_cavern_reached(&LG, pg, 3),
       "Cangrejo's 72F1 pokes set: beaten, cavern 2 reached, not 3");
    memcpy(pg, d->stdply, 256);
    pg[0xC4] = (uint8_t)d->boss[tk].map;
    ck(legend_cavern_reached(&LG, pg, d->map_cavern[d->boss[tk].map]), "in a cavern's map: that cavern is reached");
    memcpy(pg, d->stdply, 256);
    pg[0x49] = 0xFF;
    ck(legend_boss_beaten(&LG, pg, find_boss(BOSS_MAO2)), "Jashiin: the ending flag [49]");

    /* the pages, hidden and shown */
    memcpy(pg, d->stdply, 256);
    legend_build(&LG, pg, 1);
    ck(!page_has(LG_BOSSES, "Cangrejo") && LG.hidden[LG_BOSSES] == d->nboss, "hidden: no boss on a new game (%d hidden)", LG.hidden[LG_BOSSES]);
    ck(!page_has(LG_SPELLS, "Espada") && LG.hidden[LG_SPELLS] == 7, "hidden: no spell before a sage teaches one");
    ck(page_has(LG_TOWNS, "Muralla Town") && !page_has(LG_TOWNS, d->town_label[9]) && LG.hidden[LG_TOWNS] == 8, "hidden: the start towns only");
    ck(page_has(LG_ENEMIES, d->cavern_place[1]) && !page_has(LG_ENEMIES, d->cavern_place[2]) && LG.hidden[LG_ENEMIES] == 7, "hidden: cavern 1's enemies only");
    ck(!page_has(LG_ARMS, d->arm_name[5]) && page_has(LG_ARMS, d->arm_name[4]), "hidden: the Enchantment sword, not the shop's");
    ck(!page_has(LG_ITEMS, d->worn_name[1]) && page_has(LG_ITEMS, d->msg_key), "hidden: the shoes not found yet");
    int n_hidden = legend_count(&LG, LG_BOSSES);
    pg[0xBB] = 0xFF; pg[0x9E] = 1;
    for (int k = 0; k < b->nflag; k++) pg[b->flag_addr[k]] |= b->flag_val[k];
    legend_build(&LG, pg, 1);
    ck(page_has(LG_BOSSES, "Cangrejo") && !page_has(LG_BOSSES, "Pulpo") && page_has(LG_SPELLS, "Espada") && !page_has(LG_SPELLS, "Saeta")
       && page_has(LG_ITEMS, d->worn_name[1]), "a beaten boss, a learned spell and worn shoes show; the rest stays hidden");
    ck(legend_count(&LG, LG_BOSSES) > n_hidden, "...and the page grows");
    legend_build(&LG, pg, 0);
    ck(page_has(LG_BOSSES, "Jashiin") && page_has(LG_SPELLS, "Guerra") && page_has(LG_TOWNS, d->town_label[9]) && LG.hidden[LG_TOWNS] == 0,
       "Hide unreached off: everything");
    /* every line fits a row; running text fits a phone */
    int fits = 1, nonempty = 1;
    for (int p = 0; p < LG_PAGES; p++) {
        if (legend_count(&LG, p) < 10) nonempty = 0;
        for (int i = 0; i < legend_count(&LG, p); i++) {
            const LegendLine *l = legend_get(&LG, p, i);
            if (l->kind == LGL_TEXT && (int)strlen(l->label) > LEGEND_WRAP + 2) { fits = 0; printf("  [%s] ", l->label); }
            if (l->kind == LGL_ROW && strlen(l->label) + strlen(l->value) > 40) { fits = 0; printf("  [%s|%s] ", l->label, l->value); }
        }
    }
    ck(fits, "every line fits a phone's row");
    ck(nonempty && legend_count(&LG, LG_TOWNS) + 2 < MENU_MAX_ROWS && legend_count(&LG, LG_ITEMS) < MENU_MAX_ROWS, "pages full, inside the menu's rows");
    /* the record is only read */
    uint8_t before[256]; memcpy(before, pg, 256);
    legend_build(&LG, pg, 1);
    ck(!memcmp(before, pg, 256), "building never writes the record");
    memset(&G, 0, sizeof G);
    memcpy(G.page, d->stdply, 256); player_page_pull(&G);
    G.level = 7; G.sword = 3; G.cur_map = 0x83;
    uint8_t gp[256], keep[256];
    memcpy(keep, G.page, 256);
    legend_page_of(&LG, &G, gp);
    ck(gp[0x8D] == 7 && gp[0x92] == 3 && gp[0xC4] == 0x83 && !memcmp(keep, G.page, 256), "the record of a game: the hot fields copied in, the game untouched");
    legend_page_of(&LG, NULL, gp);
    ck(!memcmp(gp, d->stdply, 256), "no game: the new-game record");
}

/* the pages through the menu model, the way main.c's host serves them */
static int h_get(void *c, int id, int arg) { (void)c; (void)arg; return id == MI_LEG_HIDE; }
static int h_info(void *c, int id, int i, char *label, size_t ln, char *value, size_t vn)
{
    (void)c;
    if (id < MI_LEG_ITEMS || id > MI_LEG_ENEMIES) return 0;
    const LegendLine *l = legend_get(&LG, id - MI_LEG_ITEMS, i);
    if (!l) return 0;
    snprintf(label, ln, "%s", l->label); snprintf(value, vn, "%s", l->value);
    return l->kind;
}
static const MenuHost H = { NULL, h_get, NULL, NULL, NULL, NULL, NULL, h_info };

static int row_of(const Menu *m, const char *label)
{
    for (int i = 0; i < m->nrows; i++) if (!strcmp(m->row[i].label, label)) return i;
    return -1;
}

static void t_menu(void)
{
    printf("menu            ");
    legend_build(&LG, NULL, 0);
    static Menu m;
    menu_init(&m, MENU_SHOW_DESKTOP);
    menu_open(&m, &H);
    int lr = row_of(&m, "Legend");
    ck(lr == row_of(&m, "Map") + 1 && m.row[lr].it->kind == MK_SUBMENU && !strcmp(m.row[lr].it->hint, "L"), "the main page: Legend after Map, key L");
    m.cur[0] = lr;
    ck(menu_nav(&m, &H, MN_OK) == MR_PAGE && menu_page(&m) == MP_LEGEND && !strcmp(menu_page_title(MP_LEGEND), "Legend"), "it opens the Legend page");
    ck(row_of(&m, "Items") == 0 && row_of(&m, "Enemies") == 5 && row_of(&m, "Hide unreached") == 6 && m.row[6].v == 1 && m.nrows == 8,
       "six pages, Hide unreached (on), Back");
    m.cur[1] = row_of(&m, "Bosses");
    ck(menu_nav(&m, &H, MN_OK) == MR_PAGE && menu_page(&m) == MP_LEG_BOSSES && !strcmp(menu_page_title(MP_LEG_BOSSES), "Bosses"), "Bosses");
    ck(m.nrows == legend_count(&LG, LG_BOSSES) + 1 && m.row[m.nrows - 1].it->kind == MK_BACK, "the page's lines and Back");
    ck(menu_cursor(&m) == 0, "it opens at the top");
    int h1 = -1, h2 = -1;
    for (int i = 0; i < m.nrows; i++) if (m.row[i].v == MENU_INFO_HEAD && m.row[i].it->kind == MK_INFOLIST) { if (h1 < 0) h1 = i; else if (h2 < 0) h2 = i; }
    ck(h1 > 0 && !strcmp(m.row[h1].label, "Cangrejo") && m.row[1].v != MENU_INFO_HEAD, "lines keep their kind (headings, text)");
    ck(menu_nav(&m, &H, MN_RIGHT) == MR_MOVED && menu_cursor(&m) == h1 && m.top[m.depth] == h1, "Right: the next heading, scrolled to the top");
    ck(menu_nav(&m, &H, MN_RIGHT) == MR_MOVED && menu_cursor(&m) == h2, "...and the one after");
    ck(menu_nav(&m, &H, MN_LEFT) == MR_MOVED && menu_cursor(&m) == h1, "Left: the one before");
    ck(menu_nav(&m, &H, MN_LEFT) == MR_PAGE && menu_page(&m) == MP_LEGEND, "Left before the first heading: back to the Legend page");
    ck(menu_nav(&m, &H, MN_DOWN) == MR_MOVED, "Down moves");
    m.cur[1] = row_of(&m, "Spells"); menu_nav(&m, &H, MN_OK);
    m.cur[m.depth] = m.nrows - 2;
    ck(menu_nav(&m, &H, MN_RIGHT) == MR_NONE && menu_page(&m) == MP_LEG_SPELLS, "Right after the last heading: nothing");
    menu_close(&m);
    menu_open_page(&m, &H, MP_LEGEND);
    ck(m.open && menu_page(&m) == MP_LEGEND && m.depth == 1 && menu_cursor(&m) == 0, "menu_open_page: the L key's way in");
    ck(menu_nav(&m, &H, MN_BACK) == MR_PAGE && menu_page(&m) == MP_MAIN, "...Back to the main page");
    /* a long page lays out and scrolls on a phone */
    menu_init(&m, MENU_SHOW_MOBILE);
    menu_open_page(&m, &H, MP_LEG_TOWNS);
    MenuLayout L;
    menu_layout(&L, &m, 1080, 2400, MENU_LAYOUT_MOBILE, 0);
    ck(m.nrows > L.nvis && L.nvis >= 8, "a phone shows a screenful (%d of %d)", L.nvis, m.nrows);
    int fit = 1;
    for (int i = 0; i < m.nrows; i++) {
        const MenuRow *r = &m.row[i];
        if (r->it->kind != MK_INFOLIST) continue;
        int w = r->v == MENU_INFO_TEXT || !r->value[0] ? menufont_text_width(r->label, L.scale)
                                                       : menufont_text_width(r->label, L.scale) + menufont_text_width(r->value, L.scale);
        if (w > L.row_w - L.row_h / 3) { fit = 0; printf("  [%s|%s] ", r->label, r->value); }
    }
    ck(fit, "every Towns line fits a 1080-wide portrait phone at scale %d", L.scale);
    menu_scroll(&m, &L, 1000);
    ck(m.top[m.depth] == m.nrows - L.nvis, "a drag scrolls to the end");
}

static void dump(int all)
{
    legend_build(&LG, LG.d.stdply, !all);
    for (int p = 0; p < LG_PAGES; p++) {
        printf("==== %s (%d lines)\n", legend_title(p), legend_count(&LG, p));
        for (int i = 0; i < legend_count(&LG, p); i++) {
            const LegendLine *l = legend_get(&LG, p, i);
            if (l->kind == LGL_HEAD) printf("## %-38s %s\n", l->label, l->value);
            else if (l->kind == LGL_TEXT) printf("   %s\n", l->label);
            else printf("   %-26s | %s\n", l->label, l->value);
        }
    }
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "../zeliard";
    int have = legend_load(&LG, dir) == 0;
    if (argc > 2 && !strcmp(argv[2], "--dump")) { dump(argc > 3 && !strcmp(argv[3], "all")); return 0; }
    t_text();      printf("ok\n");
    if (have) {
        t_tables(dir); printf("ok\n");
        t_damage();    printf("ok\n");
        t_spoilers();  printf("ok\n");
        t_menu();      printf("ok\n");
    } else printf("legend          skipped: no game files in %s (%s)\n", dir, LG.d.missing);
    legend_free(&LG);
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
