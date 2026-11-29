/* ParlorNet Play's core: the Grid Words and Rummy Tile colors. See pal.h. */
#include <math.h>
#include <string.h>
#include "platform.h"
#include "str.h"
#include "pal.h"

typedef struct { char id[24], name[40]; unsigned c[PAL_ELEMENTS]; } preset;
typedef struct {
    char names[PAL_ELEMENTS][32], def[24], value[96];
    preset p[PAL_PRESETS];
    int n, have;
} family;

static const char *FILE_OF[2] = {"palette.json", "rummytile-colours.json"};
static const char *EL[2][PAL_ELEMENTS] = {{"board", "tw", "dw", "tl", "dl", "tile", "letter"},
                                          {"table", "tile", "ink", "r", "b", "k", "y"}};
static const char *NAME[2][PAL_ELEMENTS] = {
    {"Board", "Triple word", "Double word", "Triple letter", "Double letter", "Tiles", "Letters"},
    {"Table", "Tiles", "Joker star", "Red (R)", "Blue (B)", "Black (K)", "Yellow (Y)"}};
/* the default palettes, Slate, for a platform that cannot fetch the parlor's presets */
static const unsigned FALLBACK[2][PAL_ELEMENTS] = {{0x2f343b, 0xe07b00, 0xf5d22e, 0x7b3aa8, 0xc9b6f5, 0xfafafa, 0x15181c},
                                                   {0x24313c, 0xe0e8f5, 0x15181c, 0xa8241c, 0x2563c9, 0x1b1e23, 0xa07c00}};
static family F[2];
static gw_pal gw;
static rt_pal rt;

/* ---- color arithmetic, as the server's (adapters/palette.py) --------------------------------------------------- */
static float ch(unsigned c, int i) { return ((c >> (16 - 8 * i)) & 255) / 255.0f; }
static float lin(float x) { return x <= 0.04045f ? x / 12.92f : (float)pow((x + 0.055f) / 1.055f, 2.4f); }
float pal_lum(unsigned c) { return 0.2126f * lin(ch(c, 0)) + 0.7152f * lin(ch(c, 1)) + 0.0722f * lin(ch(c, 2)); }
float pal_contrast(unsigned a, unsigned b) {
    float x = pal_lum(a), y = pal_lum(b);
    return ((x > y ? x : y) + 0.05f) / ((x > y ? y : x) + 0.05f);
}
unsigned pal_mix(unsigned a, unsigned b, float t) {
    unsigned out = 0;
    int i;
    for (i = 0; i < 3; i++) {
        float x = ch(a, i), y = ch(b, i);
        int v = (int)floor((x + (y - x) * t) * 255 + 0.5f);
        out = (out << 8) | (unsigned)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
    return out;
}
static unsigned best_ink(unsigned bg, const unsigned *cands, int n) {
    unsigned best = cands[0];
    int i;
    for (i = 1; i < n; i++) if (pal_contrast(bg, cands[i]) > pal_contrast(bg, best)) best = cands[i];
    return best;
}

void pal_gw_derive(const unsigned *b, gw_pal *o) {
    static const unsigned DL[2] = {0x15181c, 0xffffff};
    unsigned acc[4], arrow[5];
    int i, n = 0;
    o->board = b[0]; o->tw = b[1]; o->dw = b[2]; o->tl = b[3]; o->dl = b[4]; o->tile = b[5]; o->letter = b[6];
    o->grid = pal_lum(b[0]) < 0.18f ? pal_mix(b[0], 0xffffff, 0.16f) : pal_mix(b[0], 0x000000, 0.32f);
    o->label_tw = best_ink(b[1], DL, 2); o->label_dw = best_ink(b[2], DL, 2);
    o->label_tl = best_ink(b[3], DL, 2); o->label_dl = best_ink(b[4], DL, 2);
    /* the blank's letter: the first premium color that reads on a tile (tl, tw, dl, dw), else the letters' */
    {
        unsigned order[4];
        order[0] = b[3]; order[1] = b[1]; order[2] = b[4]; order[3] = b[2];
        for (i = 0; i < 4; i++) if (pal_contrast(order[i], b[5]) >= 3) acc[n++] = order[i];
    }
    o->blank = n ? acc[0] : b[6];
    arrow[0] = b[5]; arrow[1] = b[2]; arrow[2] = b[4]; arrow[3] = 0x15181c; arrow[4] = 0xffffff;
    o->arrow = best_ink(b[0], arrow, 5);
    o->points = b[6];
}

void pal_rt_derive(const unsigned *b, rt_pal *o) {
    int dark = pal_contrast(b[0], 0x15181c) < pal_contrast(b[0], 0xffffff);
    o->table = b[0]; o->tile = b[1]; o->ink = b[2]; o->r = b[3]; o->b = b[4]; o->k = b[5]; o->y = b[6];
    o->tray = dark ? pal_mix(b[0], 0xffffff, 0.10f) : pal_mix(b[0], 0x000000, 0.12f);
    o->mark = dark ? 0xffffff : 0x15181c;
}

/* ---- a value: a preset's id, or custom: and seven colors -------------------------------------------------------- */
static int hexval(const char *s, unsigned *out) {
    int i;
    unsigned v = 0;
    for (i = 0; i < 6; i++) {
        char c = s_lower(s[i]);
        if (c >= '0' && c <= '9') v = v * 16 + (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v = v * 16 + (unsigned)(c - 'a' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}
static int decode(int fam, const char *value, unsigned *base) {
    family *f = &F[fam];
    char v[96];
    int i;
    s_cpy(v, value, sizeof v);
    for (i = 0; v[i]; i++) v[i] = s_lower(v[i]);
    while (i && v[i - 1] == ' ') v[--i] = 0;
    for (i = 0; i < f->n; i++) if (s_eq(f->p[i].id, v)) { memcpy(base, f->p[i].c, sizeof f->p[i].c); return 1; }
    if (s_starts(v, "custom:") && strlen(v) == 7 + 7 * 7 - 1) {
        for (i = 0; i < PAL_ELEMENTS; i++) {
            if (!hexval(v + 7 + i * 7, &base[i])) return 0;
            if (i < PAL_ELEMENTS - 1 && v[7 + i * 7 + 6] != ',') return 0;
        }
        return 1;
    }
    return 0;
}
static void apply(int fam) {
    unsigned base[PAL_ELEMENTS];
    pal_base(fam, base);
    if (fam == PAL_GW) pal_gw_derive(base, &gw); else pal_rt_derive(base, &rt);
}
void pal_base(int fam, unsigned *base) {
    family *f = &F[fam];
    if (f->value[0] && decode(fam, f->value, base)) return;
    if (decode(fam, f->def, base)) return;
    memcpy(base, FALLBACK[fam], sizeof FALLBACK[fam]);
}
void pal_gw_set(const char *value) { s_cpy(F[PAL_GW].value, value, sizeof F[PAL_GW].value); apply(PAL_GW); }
void pal_rt_set(const char *value) { s_cpy(F[PAL_RT].value, value, sizeof F[PAL_RT].value); apply(PAL_RT); }
const gw_pal *pal_gw(void) { return &gw; }
const rt_pal *pal_rt(void) { return &rt; }
int pal_presets(int fam) { return F[fam].n; }
int pal_have(int fam) { return F[fam].have; }
const char *pal_preset_name(int fam, int i) { return F[fam].p[i].name; }
void pal_preset_colors(int fam, int i, unsigned *base) { memcpy(base, F[fam].p[i].c, sizeof F[fam].p[i].c); }
const char *pal_element(int fam, int k) { return F[fam].names[k][0] ? F[fam].names[k] : NAME[fam][k]; }
const char *pal_value(int fam) { return F[fam].value; }
const char *pal_default(int fam) { return F[fam].def; }

void pal_encode(int fam, const unsigned *base, char *out, int size) {
    family *f = &F[fam];
    int i, k;
    for (i = 0; i < f->n; i++) {
        for (k = 0; k < PAL_ELEMENTS && f->p[i].c[k] == base[k]; k++) {}
        if (k == PAL_ELEMENTS) { s_cpy(out, f->p[i].id, size); return; }
    }
    s_cpy(out, "custom:", size);
    for (i = 0; i < PAL_ELEMENTS; i++) {
        char h[8];
        unsigned v = base[i];
        for (k = 5; k >= 0; k--) { h[k] = "0123456789abcdef"[v & 15]; v >>= 4; }
        h[6] = i < PAL_ELEMENTS - 1 ? ',' : 0; h[7] = 0;
        s_cat(out, h, size);
    }
}

/* ---- the presets, from the parlor's JSON ------------------------------------------------------------------------
 * A small reader for the files' shape: it walks the JSON and hands each string with its path, such as
 * "presets.1.colours.board" or "names.tw", to found(). */
typedef struct { const char *p, *end; int fam; } reader;
static void found(reader *r, const char *path, const char *value);
static void skip_ws(reader *r) { while (r->p < r->end && (*r->p == ' ' || *r->p == '\n' || *r->p == '\r' || *r->p == '\t')) r->p++; }
static int read_string(reader *r, char *out, int size) {
    int o = 0;
    if (r->p >= r->end || *r->p != '"') return 0;
    r->p++;
    while (r->p < r->end && *r->p != '"') {
        char c = *r->p++;
        if (c == '\\' && r->p < r->end) {
            c = *r->p++;
            if (c == 'u') { r->p += 4; c = '?'; }
            else if (c == 'n') c = ' ';
        }
        if (o < size - 1) out[o++] = c;
    }
    out[o] = 0;
    if (r->p < r->end) r->p++;
    return 1;
}
static int read_value(reader *r, const char *path, int depth) {
    char s[128], sub[128];
    skip_ws(r);
    if (r->p >= r->end || depth > 8) return 0;
    if (*r->p == '"') { if (!read_string(r, s, sizeof s)) return 0; found(r, path, s); return 1; }
    if (*r->p == '{') {
        r->p++;
        for (;;) {
            skip_ws(r);
            if (r->p < r->end && *r->p == '}') { r->p++; return 1; }
            if (!read_string(r, s, sizeof s)) return 0;
            skip_ws(r);
            if (r->p >= r->end || *r->p != ':') return 0;
            r->p++;
            s_fmt(sub, sizeof sub, path[0] ? "%s.%s" : "%s%s", path, s);
            if (!read_value(r, sub, depth + 1)) return 0;
            skip_ws(r);
            if (r->p < r->end && *r->p == ',') r->p++;
        }
    }
    if (*r->p == '[') {
        int i = 0;
        r->p++;
        for (;; i++) {
            skip_ws(r);
            if (r->p < r->end && *r->p == ']') { r->p++; return 1; }
            s_fmt(sub, sizeof sub, "%s.%d", path, i);
            if (!read_value(r, sub, depth + 1)) return 0;
            skip_ws(r);
            if (r->p < r->end && *r->p == ',') r->p++;
        }
    }
    while (r->p < r->end && *r->p != ',' && *r->p != '}' && *r->p != ']') r->p++;     /* a number, true, false, null */
    return 1;
}
static void found(reader *r, const char *path, const char *value) {
    family *f = &F[r->fam];
    int k;
    if (s_eq(path, "default")) { s_cpy(f->def, value, sizeof f->def); return; }
    if (s_starts(path, "names.")) {
        for (k = 0; k < PAL_ELEMENTS; k++) if (s_eq(path + 6, EL[r->fam][k])) s_cpy(f->names[k], value, sizeof f->names[k]);
        return;
    }
    if (s_starts(path, "presets.")) {
        int i = (int)s_num(path + 8);
        const char *rest = strchr(path + 8, '.');
        if (i < 0 || i >= PAL_PRESETS || !rest) return;
        if (i >= f->n) f->n = i + 1;
        rest++;
        if (s_eq(rest, "id")) s_cpy(f->p[i].id, value, sizeof f->p[i].id);
        else if (s_eq(rest, "name")) s_cpy(f->p[i].name, value, sizeof f->p[i].name);
        else if (s_starts(rest, "colours.") && value[0] == '#')
            for (k = 0; k < PAL_ELEMENTS; k++) if (s_eq(rest + 8, EL[r->fam][k])) hexval(value + 1, &f->p[i].c[k]);
    }
}

void pal_start(void) {
    int i;
    for (i = 0; i < 2; i++) {
        memset(&F[i], 0, sizeof F[i]);
        s_cpy(F[i].def, "slate", sizeof F[i].def);
        if (pf_has(PF_FILES)) pf_fetch(100 + i, FILE_OF[i]);
    }
    apply(PAL_GW); apply(PAL_RT);
}

void pal_fetched(int id, const char *body, int n) {
    reader r;
    int fam = id - 100;
    if (fam < 0 || fam > 1 || n < 0) return;
    r.p = body; r.end = body + n; r.fam = fam;
    F[fam].n = 0;
    if (read_value(&r, "", 0)) F[fam].have = F[fam].n > 0;
    else F[fam].n = 0;
    apply(fam);
}
