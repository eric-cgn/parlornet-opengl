/* ParlorNet Play's core: text from glyph atlases. See text.h. */
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "text.h"
#include "testfont.h"

/* the sizes of atlas made; text larger than the largest is drawn from it, scaled */
static const int SIZES[] = {9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 22, 24, 26, 28, 32, 36, 40, 44, 48, 56, 64};
#define NSIZES ((int)(sizeof SIZES / sizeof SIZES[0]))
static const int SIZES_LOW[] = {10, 11, 12, 13, 14, 16, 18, 20, 24, 32};
#define NLOW ((int)(sizeof SIZES_LOW / sizeof SIZES_LOW[0]))
static int detail = 2;
static const unsigned EXTRA[TX_EXTRA] = {0x2026, 0x2013, 0x2022, 0x00D7, 0x2212, 0x2713, 0x25B6, 0x2605, 0x25C0, 0x25BC,
                                         0x25B2, 0x00B0, 0x00B7};
#define ATLASES 40
static tx_atlas *atlases[ATLASES];
static int natlases;

static int test_font;

void tx_set_detail(int level) { if (level != detail) { detail = level; tx_reset(); } }
void tx_test_font(int on) { if (on != test_font) { tx_reset(); test_font = on; } }

/* the bitmap face's glyphs, laid out as pf_glyphs lays out the platform's */
static int test_glyphs(int count, unsigned char *mask, int w, int max_h, int cell, int *x, int *y, int *cw, int *adv) {
    int i, X = 0, Y = 0;
    for (i = 0; i < count; i++) {
        int c = 6 * ((cell - 2) / 9 > 0 ? (cell - 2) / 9 : 1) + 4;
        if (X + c > w) { X = 0; Y += cell; }
        if (Y + cell > max_h) return -1;
        x[i] = X; y[i] = Y; cw[i] = c;
        adv[i] = 64 * (i == 0 ? c - 4 : tf_glyph(i, mask, w, X, Y, c, cell));
        X += c;
    }
    return Y + cell;
}

static int aw = 1024;           /* the atlas's width and largest height: the card's largest texture, at most 1024 */
void tx_set_max(int n) { if (n > 1024) n = 1024; if (n != aw) { aw = n; tx_reset(); } }
static int pot(int n) { int p = 1; while (p < n && p < aw) p *= 2; return p; }

/* The platform draws the glyphs; here each is copied into the atlas with a one-pixel gutter round its cell that
 * copies the cell's edge, so neighbors never bleed into each other through the filter. */
static tx_atlas *make(int px, int face, int weight) {
    unsigned codes[95 + TX_EXTRA];
    int x[95 + TX_EXTRA], y[95 + TX_EXTRA], cw[95 + TX_EXTRA], adv[95 + TX_EXTRA], i, used, cell = px * 145 / 100 + 1;
    int X = 0, Y = 0, rows;
    unsigned char *raw, *mask;
    tx_atlas *a;
    for (i = 0; i < 95; i++) codes[i] = (unsigned)(32 + i);
    for (i = 0; i < TX_EXTRA; i++) codes[95 + i] = EXTRA[i];
    raw = (unsigned char *)calloc((size_t)aw, (size_t)aw);
    mask = (unsigned char *)calloc((size_t)aw, (size_t)aw);
    a = (tx_atlas *)calloc(1, sizeof *a);
    if (!raw || !mask || !a) { free(raw); free(mask); free(a); return 0; }
    used = test_font ? test_glyphs(95 + TX_EXTRA, raw, aw, aw, cell, x, y, cw, adv)
                     : pf_glyphs(px, face, weight, codes, 95 + TX_EXTRA, raw, aw, aw, cell, x, y, cw, adv);
    if (used <= 0) { free(raw); free(mask); free(a); return 0; }
    if (face == PF_MONO) {
        /* a fixed pitch whatever the platform's face is: every glyph advances as the 0 does, so columns hold */
        for (i = 0; i < 95 + TX_EXTRA; i++) adv[i] = adv['0' - 32];
    }
    for (i = 0; i < 95 + TX_EXTRA; i++) {
        int r, c;
        if (X + cw[i] + 2 > aw) { X = 0; Y += cell + 2; }
        if (Y + cell + 2 > aw) { free(raw); free(mask); free(a); return 0; }
        for (r = -1; r <= cell; r++) for (c = -1; c <= cw[i]; c++) {
            int sr = r < 0 ? 0 : r >= cell ? cell - 1 : r, sc = c < 0 ? 0 : c >= cw[i] ? cw[i] - 1 : c;
            mask[(Y + 1 + r) * aw + X + 1 + c] = raw[(y[i] + sr) * aw + x[i] + sc];
        }
        a->g[i].x = X + 1; a->g[i].y = Y + 1; a->g[i].cw = cw[i]; a->g[i].adv = adv[i] / 64.0f;
        X += cw[i] + 2;
    }
    free(raw);
    rows = Y + cell + 2;
    a->px = px; a->weight = weight; a->face = face; a->w = aw; a->h = pot(rows); a->cell_h = cell; a->mask = mask;
    if (detail == 1) {
        /* high detail: the texture is the coverage alone, in the card's 4 bits (GL_ALPHA4), which GL modulates the vertex color by */
        glGenTextures(1, &a->tex);
        glBindTexture(GL_TEXTURE_2D, a->tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA4, a->w, a->h, 0, GL_ALPHA, GL_UNSIGNED_BYTE, mask);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    } else if (detail == 2) {
        /* extreme: white, with the coverage as its alpha, at 8 bits. (At the lowest detail the glyphs are drawn from a shared sheet of
         * strings that gfx.c builds from the coverage image, and no texture is made.) */
        unsigned char *rgba = (unsigned char *)malloc((size_t)a->w * a->h * 4);
        int k;
        if (!rgba) { free(mask); free(a); return 0; }
        for (k = 0; k < a->w * a->h; k++) { rgba[k * 4] = rgba[k * 4 + 1] = rgba[k * 4 + 2] = 255; rgba[k * 4 + 3] = mask[k]; }
        glGenTextures(1, &a->tex);
        glBindTexture(GL_TEXTURE_2D, a->tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, a->w, a->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        free(rgba);
    }
    return a;
}

int tx_count(void) { return natlases; }
void tx_largest(int *w, int *h) {
    int i;
    *w = *h = 0;
    for (i = 0; i < natlases; i++) if (atlases[i]->w * atlases[i]->h > *w * *h) { *w = atlases[i]->w; *h = atlases[i]->h; }
}
long tx_bytes(void) {
    long n = 0;
    int i;
    for (i = 0; i < natlases; i++) if (atlases[i]->tex) n += detail == 2 ? (long)atlases[i]->w * atlases[i]->h * 4 : (long)atlases[i]->w * atlases[i]->h / 2;
    return n;
}

const tx_atlas *tx_atlas_for(float want, int weight) {
    const int *list = detail == 0 ? SIZES_LOW : SIZES;
    int n = detail == 0 ? NLOW : NSIZES, idx = n - 1, i, face = weight & TX_MONO ? PF_MONO : weight & TX_SERIF ? PF_SERIF : PF_SANS;
    weight &= ~(TX_SERIF | TX_MONO);
    weight = weight >= 650 ? 700 : weight >= 550 ? 600 : 400;
    for (i = 0; i < n; i++) if (list[i] >= want - 0.25f) { idx = i; break; }
    /* a size that does not fit in the card's largest texture gives way to the next one smaller (the text is scaled) */
    for (; idx >= 0; idx--) {
        int px = list[idx];
        for (i = 0; i < natlases; i++) if (atlases[i]->px == px && atlases[i]->weight == weight && atlases[i]->face == face) return atlases[i];
        if (natlases == ATLASES) return natlases ? atlases[0] : 0;
        atlases[natlases] = make(px, face, weight);
        if (atlases[natlases]) return atlases[natlases++];
    }
    return 0;
}

const tx_glyph *tx_glyph_of(const tx_atlas *a, unsigned char c) {
    if (c >= 32 && c < 127) return &a->g[c - 32];
    if (c >= 0x80 && c < 0x80 + TX_EXTRA) return &a->g[95 + c - 0x80];
    return &a->g['?' - 32];
}

float tx_width(const tx_atlas *a, const char *s, int n) {
    float w = 0;
    int i;
    for (i = 0; i < n && s[i]; i++) w += tx_glyph_of(a, (unsigned char)s[i])->adv;
    return w;
}

static void paint_at(pn_image *im, const char *s, float left, float y, float size, int weight, unsigned rgb, float alpha) {
    const tx_atlas *a = tx_atlas_for(size, weight);
    float k, pen;
    int i;
    if (!a) return;
    k = size / a->px; pen = left;
    for (i = 0; s[i]; i++) {
        const tx_glyph *g = tx_glyph_of(a, (unsigned char)s[i]);
        if (s[i] != ' ')
            pn_blit_mask(im, a->mask + g->y * a->w + g->x, g->cw, a->cell_h, a->w, pen - 2 * k, y - a->cell_h * k / 2, k, rgb, alpha);
        pen += g->adv * k;
    }
}
void tx_paint(pn_image *im, const char *s, float x, float y, float size, int weight, unsigned rgb, float alpha) {
    const tx_atlas *a = tx_atlas_for(size, weight);
    if (!a) return;
    paint_at(im, s, x - tx_width(a, s, (int)strlen(s)) * size / a->px / 2, y, size, weight, rgb, alpha);
}
void tx_paint_right(pn_image *im, const char *s, float x, float y, float size, int weight, unsigned rgb, float alpha) {
    const tx_atlas *a = tx_atlas_for(size, weight);
    if (!a) return;
    paint_at(im, s, x - tx_width(a, s, (int)strlen(s)) * size / a->px, y, size, weight, rgb, alpha);
}

void tx_reset(void) {
    int i;
    for (i = 0; i < natlases; i++) { if (atlases[i]->tex) glDeleteTextures(1, &atlases[i]->tex); free(atlases[i]->mask); free(atlases[i]); }
    natlases = 0;
}
