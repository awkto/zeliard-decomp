/* legend.h -- the in-game legend / compendium (issue #149): the model half.
 *
 * Pure C, no SDL, like menu.c.  legend_load() reads the game's own tables out of
 * the game files at run time -- the shop overlays' name, price and description
 * tables, select.bin's names and potion table, fight.bin's damage tables and
 * messages, the kenjpro sage tables, every AI and boss overlay's header, the
 * town maps and the 31 system maps -- and legend_build() turns them, with the
 * player's record, into six pages of text lines (Items, Weapons & shields,
 * Spells, Towns, Bosses, Enemies).  The in-game menu shows the lines as its
 * MK_INFOLIST rows (main.c's host, menu_sdl.c's drawing), so the legend scrolls,
 * takes the pad, the keys and the fingers exactly like the rest of the menu.
 *
 * Numbers that exist in the original only as code (the potion effects, the
 * boss damage rules, the enemies' starting HP, the shield formula) come from the
 * port's own C, each with the original address the port cites.  Nothing here is
 * typed in from a guide.  What the port does not know is marked as such.
 *
 * Spoilers: with `hide` set, legend_build() leaves out what the player's record
 * says has not been reached yet (see legend.c "the spoiler rule").
 *
 * The legend only reads.  It never touches the engine, so opening it changes
 * nothing in a game (it is presentation only, like the menu). */
#ifndef ZEL_LEGEND_H
#define ZEL_LEGEND_H
#include <stddef.h>
#include <stdint.h>

enum { LG_ITEMS = 0, LG_ARMS, LG_SPELLS, LG_TOWNS, LG_BOSSES, LG_ENEMIES, LG_PAGES };

/* a line's kind; the menu draws them differently (menu.h MENU_INFO_*) */
enum { LGL_ROW = 1,        /* label on the left, value on the right */
       LGL_HEAD = 2,       /* an entry's title (gold); Left / Right jump between them */
       LGL_TEXT = 3 };     /* a line of running text, the whole width */

#define LEGEND_TEXT  48     /* = MENU_TEXT: a line's label / value, NUL included */
#define LEGEND_WRAP  34     /* running text is wrapped to this many columns (a phone in portrait fits ~36) */
#define LEGEND_MAX_LINES 600

typedef struct LegendLine {
    uint8_t kind;
    char    label[LEGEND_TEXT];
    char    value[LEGEND_TEXT];
} LegendLine;

#define LEGEND_TOWNS   10   /* cmap .. esmp */
#define LEGEND_IDS      9   /* the shops' per-town tables, town id 1..9 */
#define LEGEND_MAPS    31   /* the system maps MP10 .. MPA0 */
#define LEGEND_BOSSES  11

typedef struct LegendBoss {
    int      ai;                    /* the 9CBC request index (boss.h BOSS_*) */
    int      map;                   /* its system map, -1 when none was found */
    char     name[24];              /* the overlay's own [A002]+9 name record */
    uint16_t hp, exp, almas;        /* [A002]+3, +5, +B */
    uint8_t  flag_addr[4], flag_val[4]; int nflag;   /* the room's 72F1 page pokes: set = beaten */
    int      by_door;                                /* ...none: its exit door's 7B25 flag instead */
    char     after[4][24]; int nafter;               /* what the room holds once it is beaten (mapview_items) */
} LegendBoss;

typedef struct LegendEnemy {
    int     cls;                    /* the AI class 0..7 */
    int     count;                  /* records of it in the cavern's maps */
    uint8_t exp, contact;           /* A008 / A010 */
    uint8_t drop[4]; int has_drop;  /* [[A006] + class*2] */
} LegendEnemy;

typedef struct LegendData {
    int      ok;                    /* 1 once every table loaded */
    char     missing[160];          /* what could not be read, for the page and the log */
    /* the shops */
    char     arm_name[12][24];      /* armrpro AD05: swords 0..5, shields 6..11 */
    char    *arm_desc[12];          /* armrpro B3DE: the shopkeeper's words, plain text */
    uint32_t arm_price[LEGEND_IDS][12];   /* armrpro BAA7 -> 9 x 12 {u8 hi, u16 lo} */
    uint16_t shield_dur[6];         /* armrpro A6BF */
    char     drug_name[8][24];      /* drugpro B08A */
    char    *drug_desc[8];          /* drugpro AB3A */
    uint32_t drug_price[LEGEND_IDS][8];   /* drugpro B10C */
    uint16_t inn_price[LEGEND_IDS]; /* innapro A2D1 */
    uint8_t  bank_in[LEGEND_IDS], bank_out[LEGEND_IDS];   /* bankpro A8FA */
    char     sage_name[8][24];      /* kenjpro ACBD label records */
    uint8_t  sage_cap[8];           /* kenjpro A2AC */
    uint16_t level_hp[16];          /* kenjpro A380: 9 bytes a level, u16 HP then 7 charges */
    uint8_t  level_magic[16][7];
    uint16_t exp_next[16];          /* kenjpro A28C */
    /* select.bin */
    char     spell_name[7][16];     /* AAB8 */
    char     worn_name[6][24];      /* AAF3: [1..5] Feruza .. Asbestos (two strings each, joined) */
    uint16_t holy_water[6];         /* A520 */
    /* fight.bin */
    uint8_t  sword_base[6];         /* 98B8 */
    uint8_t  magic_base[7];         /* 98BE */
    uint8_t  hazard[9];             /* 7516 */
    char     msg_key[24], msg_lion[32], msg_hero_crest[24], msg_glory_crest[24];   /* 9A1E.. "You get ..." */
    /* STDPLY.BIN */
    uint8_t  stdply[256];
    /* the towns */
    char     town_label[LEGEND_TOWNS][24];
    int      town_id[LEGEND_TOWNS];
    uint8_t  town_shops[LEGEND_TOWNS];    /* bit d = a door to shop dest d (0 king .. 7 inn) */
    int      ntowns;
    /* the caverns */
    char     map_name[LEGEND_MAPS][16];
    char     map_place[LEGEND_MAPS][32];  /* the map's own place label, "Cavern of Malicia" */
    uint8_t  map_cavern[LEGEND_MAPS], map_ai[LEGEND_MAPS];
    char     cavern_place[10][32];
    LegendEnemy enemy[10][8]; int nenemy[10];
    LegendBoss  boss[LEGEND_BOSSES]; int nboss;
} LegendData;

typedef struct Legend {
    LegendData  d;
    LegendLine *line[LG_PAGES];
    int         n[LG_PAGES];
    int         hidden[LG_PAGES];   /* entries the spoiler rule left out */
} Legend;

/* Read every table out of the game folder `dir`.  0 when all of them loaded;
 * -1 when something was missing (d.missing says what, and the pages say so too;
 * whatever did load is still shown). */
int  legend_load(Legend *L, const char *dir);
void legend_free(Legend *L);

/* The player's record the pages are built from: the 256-byte page (docs/STATE_PAGE.md)
 * with the engine's hot fields written in (player_page_push, but into `out`, so the
 * game itself is never touched).  `g` may be NULL: then the new-game record. */
struct Game;
void legend_page_of(const Legend *L, const struct Game *g, uint8_t out[256]);

/* Build the six pages.  `page` = the record above (NULL: no game yet, the
 * new-game record is used and nothing counts as reached but the start).
 * `hide` = leave out what has not been reached (the spoiler option). */
void legend_build(Legend *L, const uint8_t *page, int hide);

int               legend_count(const Legend *L, int pg);
const LegendLine *legend_get(const Legend *L, int pg, int i);
const char       *legend_title(int pg);

/* ------------------------------------------------ helpers the tests also use */
/* The spoiler rule's answers for a record (see legend.c). */
int  legend_town_reached(const Legend *L, const uint8_t *page, int town);     /* town 0..9 */
int  legend_boss_beaten(const Legend *L, const uint8_t *page, int b);        /* index into d.boss */
int  legend_cavern_reached(const Legend *L, const uint8_t *page, int cavern); /* 1..8 */
/* The damage one hit from `src` (fight.bin 9851's sources: 1 sword, 2..8 the spells, 9 an orb)
 * does to boss overlay `ai`, at `level` with sword `sword` and Sabre Oil `bonus`, on a weak
 * point or not; the port's boss_*.c rules.  -1 for an overlay it does not know. */
int  legend_boss_hit(const Legend *L, int ai, int src, int level, int sword, int bonus, int weak);
/* fight.bin 9851 from the tables legend_load read: the same numbers as combat.c damage_for_source */
int  legend_damage(const Legend *L, int src, int level, int sword, int bonus);
/* Text from a shop overlay script: '\' -> apostrophe, '/' -> a space, ends at a control byte. */
void legend_plain(const uint8_t *s, size_t max, char *out, size_t n);
/* Word-wrap `s` into lines of at most `w` columns; returns the count, at most `max`. */
int  legend_wrap(const char *s, int w, char out[][LEGEND_TEXT], int max);

#endif
