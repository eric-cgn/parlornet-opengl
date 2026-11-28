/* ParlorNet Play's core: text from glyph atlases. See text.h. */
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "text.h"

static const int SIZES[] = {9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 22, 24, 26, 28, 32, 36, 40, 44, 48, 56, 64, 72, 80, 96, 120};
#define NSIZES ((int)(sizeof SIZES / sizeof SIZES[0]))
static const unsigned EXTRA[TX_EXTRA] = {0x2026, 0x2013, 0x2022, 0x00D7, 0x2212, 0x2713, 0x25B6, 0x2605};
#define ATLASES 24
static tx_atlas *atlases[ATLASES];
static int natlases;

static int pot(int n) { int p = 1; while (p < n && p < 1024) p *= 2; return p; }

static tx_atlas *make(int px, int weight) {
    unsigned codes[95 + TX_EXTRA];
    int x[95 + TX_EXTRA], y[95 + TX_EXTRA], cw[95 + TX_EXTRA], adv[95 + TX_EXTRA], i, used, cell = px * 145 / 100 + 1;
    unsigned char *mask;
    tx_atlas *a;
    for (i = 0; i < 95; i++) codes[i] = (unsigned)(32 + i);
    for (i = 0; i < TX_EXTRA; i++) codes[95 + i] = EXTRA[i];
    mask = (unsigned char *)calloc(1024, 1024);
    if (!mask) return 0;
    used = pf_glyphs(px, weight, codes, 95 + TX_EXTRA, mask, 1024, 1024, cell, x, y, cw, adv);
    if (used <= 0) { free(mask); return 0; }
    a = (tx_atlas *)calloc(1, sizeof *a);
    if (!a) { free(mask); return 0; }
    a->px = px; a->weight = weight; a->w = 1024; a->h = pot(used); a->cell_h = cell; a->mask = mask;
    for (i = 0; i < 95 + TX_EXTRA; i++) { a->g[i].x = x[i]; a->g[i].y = y[i]; a->g[i].cw = cw[i]; a->g[i].adv = adv[i] / 64.0f; }
    {
        /* the texture: white, with the coverage as its alpha */
        unsigned char *rgba = (unsigned char *)malloc((size_t)a->w * a->h * 4);
        int k;
        if (!rgba) { free(mask); free(a); return 0; }
        for (k = 0; k < a->w * a->h; k++) { rgba[k * 4] = rgba[k * 4 + 1] = rgba[k * 4 + 2] = 255; rgba[k * 4 + 3] = mask[k]; }
        glGenTextures(1, &a->tex);
        glBindTexture(GL_TEXTURE_2D, a->tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, a->w, a->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        free(rgba);
    }
    return a;
}

const tx_atlas *tx_atlas_for(float want, int weight) {
    int i, px = SIZES[NSIZES - 1];
    weight = weight >= 650 ? 700 : weight >= 550 ? 600 : 400;
    for (i = 0; i < NSIZES; i++) if (SIZES[i] >= want - 0.25f) { px = SIZES[i]; break; }
    for (i = 0; i < natlases; i++) if (atlases[i]->px == px && atlases[i]->weight == weight) return atlases[i];
    if (natlases == ATLASES) return natlases ? atlases[0] : 0;
    atlases[natlases] = make(px, weight);
    return atlases[natlases] ? atlases[natlases++] : 0;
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
    for (i = 0; i < natlases; i++) { glDeleteTextures(1, &atlases[i]->tex); free(atlases[i]->mask); free(atlases[i]); }
    natlases = 0;
}
