/* ParlorNet Play's core: the Grid Words and Rummy Tile colors. A player's choice is kept with their account (PREFS
 * gwcolors and rtcolors) as a preset's id or "custom:" and seven colors. The presets come from the parlor where the
 * platform can fetch its files (palette.json and rummytile-colours.json); elsewhere only the default and the
 * player's own colors are offered. The colors worked out from the seven (the grid, the labels' ink and others) use
 * the same arithmetic as the server's. */
#ifndef PN_PAL_H
#define PN_PAL_H

#define PAL_GW 0
#define PAL_RT 1
#define PAL_ELEMENTS 7
#define PAL_PRESETS 8

/* Grid Words: board, tw, dw, tl, dl, tile, letter, and what is worked out from them */
typedef struct {
    unsigned board, tw, dw, tl, dl, tile, letter;
    unsigned grid, label_tw, label_dw, label_tl, label_dl, blank, arrow, points;
} gw_pal;
/* Rummy Tile: table, tile, ink (the joker's star), r, b, k, y, and the tray and the marks */
typedef struct { unsigned table, tile, ink, r, b, k, y, tray, mark; } rt_pal;

void pal_start(void);
void pal_fetched(int id, const char *body, int n);
/* the account's value (PREFS), "" for none */
void pal_gw_set(const char *value);
void pal_rt_set(const char *value);
const gw_pal *pal_gw(void);
const rt_pal *pal_rt(void);
void pal_gw_derive(const unsigned *base, gw_pal *out);
void pal_rt_derive(const unsigned *base, rt_pal *out);

/* for Settings: of family PAL_GW or PAL_RT */
int pal_presets(int fam);                       /* how many presets came from the parlor */
const char *pal_preset_name(int fam, int i);
void pal_preset_colors(int fam, int i, unsigned *base);
const char *pal_element(int fam, int k);        /* an element's name for people, "Triple word" */
void pal_base(int fam, unsigned *base);         /* the seven colors chosen now */
void pal_encode(int fam, const unsigned *base, char *out, int size);
const char *pal_value(int fam);                 /* the account's value, or "" */
const char *pal_default(int fam);               /* the default preset's id */
int pal_have(int fam);                          /* the presets came */

/* colors */
float pal_contrast(unsigned a, unsigned b);
unsigned pal_mix(unsigned a, unsigned b, float t);
float pal_lum(unsigned c);

#endif
