/* ParlorNet Play's core: the painter. See paint.h. Polygons are filled a row at a time: four sample lines per
 * row find where the edges cross, and each span adds its exact horizontal overlap to a coverage row, so edges
 * come out antialiased without any floating-point state that differs between compilers more than a rounding. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "paint.h"

#define SUB 4

int pn_image_new(pn_image *im, int w, int h) {
    im->w = w; im->h = h;
    im->px = (unsigned char *)calloc((size_t)w * h, 4);
    return im->px ? 0 : -1;
}

void pn_image_free(pn_image *im) { free(im->px); im->px = 0; }

static void px_copy(pn_image *im, int dx, int dy, int sx, int sy) {
    if (dx < 0 || dy < 0 || dx >= im->w || dy >= im->h) return;
    memcpy(im->px + ((size_t)dy * im->w + dx) * 4, im->px + ((size_t)sy * im->w + sx) * 4, 4);
}

void pn_image_gutter(pn_image *im, int x, int y, int w, int h) {
    int i;
    for (i = 0; i < w; i++) { px_copy(im, x + i, y - 1, x + i, y); px_copy(im, x + i, y + h, x + i, y + h - 1); }
    for (i = -1; i <= h; i++) {
        int sy = i < 0 ? y : i >= h ? y + h - 1 : y + i;
        px_copy(im, x - 1, y + i, x, sy); px_copy(im, x + w, y + i, x + w - 1, sy);
    }
}

void pn_image_place(pn_image *dst, const pn_image *src, int x, int y) {
    int j;
    for (j = 0; j < src->h; j++) {
        if (y + j < 0 || y + j >= dst->h) continue;
        memcpy(dst->px + ((size_t)(y + j) * dst->w + x) * 4, src->px + (size_t)j * src->w * 4,
               (size_t)(src->w < dst->w - x ? src->w : dst->w - x) * 4);
    }
    pn_image_gutter(dst, x, y, src->w, src->h);
}

static unsigned char byte(float v) { return (unsigned char)(v <= 0 ? 0 : v >= 1 ? 255 : (int)(v * 255 + 0.5f)); }

void pn_image_clear(pn_image *im, float r, float g, float b, float a) {
    int i, n = im->w * im->h;
    for (i = 0; i < n; i++) {
        unsigned char *q = im->px + i * 4;
        q[0] = byte(r); q[1] = byte(g); q[2] = byte(b); q[3] = byte(a);
    }
}

static void set_rgba(float *o, unsigned rgb, float a) {
    o[0] = ((rgb >> 16) & 255) / 255.0f; o[1] = ((rgb >> 8) & 255) / 255.0f; o[2] = (rgb & 255) / 255.0f; o[3] = a;
}

pn_paint pn_solid(unsigned rgb, float alpha) {
    pn_paint p;
    memset(&p, 0, sizeof p);
    p.kind = PN_SOLID; p.n = 1; p.at[0] = 0;
    set_rgba(p.rgba[0], rgb, alpha);
    return p;
}

pn_paint pn_linear(float x0, float y0, float x1, float y1, unsigned rgb0, float a0, unsigned rgb1, float a1) {
    pn_paint p;
    memset(&p, 0, sizeof p);
    p.kind = PN_LINEAR; p.x0 = x0; p.y0 = y0; p.x1 = x1; p.y1 = y1; p.n = 2;
    p.at[0] = 0; p.at[1] = 1;
    set_rgba(p.rgba[0], rgb0, a0); set_rgba(p.rgba[1], rgb1, a1);
    return p;
}

pn_paint pn_radial(float x, float y, float r0, float r1, unsigned rgb0, float a0, unsigned rgb1, float a1) {
    pn_paint p;
    memset(&p, 0, sizeof p);
    p.kind = PN_RADIAL; p.x0 = x; p.y0 = y; p.r0 = r0; p.r1 = r1; p.n = 2;
    p.at[0] = 0; p.at[1] = 1;
    set_rgba(p.rgba[0], rgb0, a0); set_rgba(p.rgba[1], rgb1, a1);
    return p;
}

void pn_paint_stop(pn_paint *p, float at, unsigned rgb, float alpha) {
    int i, j;
    if (p->n >= PN_STOPS) return;
    for (i = 0; i < p->n && p->at[i] <= at; i++) {}
    for (j = p->n; j > i; j--) { p->at[j] = p->at[j - 1]; memcpy(p->rgba[j], p->rgba[j - 1], sizeof p->rgba[j]); }
    p->at[i] = at; set_rgba(p->rgba[i], rgb, alpha);
    p->n++;
}

/* the paint's color at a pixel's center */
static void color_at(const pn_paint *p, float x, float y, float *o) {
    float t;
    int i;
    if (p->kind == PN_SOLID || p->n == 1) { memcpy(o, p->rgba[0], 4 * sizeof *o); return; }
    if (p->kind == PN_LINEAR) {
        float dx = p->x1 - p->x0, dy = p->y1 - p->y0, l2 = dx * dx + dy * dy;
        t = l2 > 0 ? ((x - p->x0) * dx + (y - p->y0) * dy) / l2 : 0;
    } else {
        float d = (float)sqrt((x - p->x0) * (x - p->x0) + (y - p->y0) * (y - p->y0));
        t = p->r1 > p->r0 ? (d - p->r0) / (p->r1 - p->r0) : 0;
    }
    if (t <= p->at[0]) { memcpy(o, p->rgba[0], 4 * sizeof *o); return; }
    if (t >= p->at[p->n - 1]) { memcpy(o, p->rgba[p->n - 1], 4 * sizeof *o); return; }
    for (i = 1; i < p->n && p->at[i] < t; i++) {}
    {
        float a = p->at[i - 1], b = p->at[i], k = b > a ? (t - a) / (b - a) : 0;
        int c;
        for (c = 0; c < 4; c++) o[c] = p->rgba[i - 1][c] + (p->rgba[i][c] - p->rgba[i - 1][c]) * k;
    }
}

/* source over, for one pixel, with coverage cov */
static void blend(unsigned char *q, const float *c, float cov) {
    float a = c[3] * cov, da = q[3] / 255.0f, oa = a + da * (1 - a);
    int k;
    if (a <= 0) return;
    if (oa <= 0) { q[0] = q[1] = q[2] = q[3] = 0; return; }
    for (k = 0; k < 3; k++) q[k] = byte((c[k] * a + q[k] / 255.0f * da * (1 - a)) / oa);
    q[3] = byte(oa);
}

/* ---- paths ---------------------------------------------------------------------------------------------------- */
void pn_path_begin(pn_path *p) { p->n = 0; p->nc = 0; }

void pn_path_point(pn_path *p, float x, float y) {
    if (p->n >= PN_PATH_MAX) return;
    p->x[p->n] = x; p->y[p->n] = y; p->n++;
}

void pn_path_close(pn_path *p) {
    if (p->nc >= PN_CONTOURS) return;
    if (p->nc && p->end[p->nc - 1] == p->n) return;
    p->end[p->nc++] = p->n;
}

void pn_path_rect(pn_path *p, float x, float y, float w, float h) {
    pn_path_point(p, x, y); pn_path_point(p, x + w, y); pn_path_point(p, x + w, y + h); pn_path_point(p, x, y + h);
    pn_path_close(p);
}

/* segments for a circle of radius r, so no point of the polygon is more than a quarter pixel inside the circle */
static int segs(float r) {
    int n;
    if (r < 1) return 8;
    n = (int)ceil(6.28318531 / acos(1 - 0.25 / r));
    return n < 8 ? 8 : n > 256 ? 256 : n;
}

static void arc(pn_path *p, float cx, float cy, float r, float a0, float a1) {
    int i, n = segs(r) / 4 + 2;
    for (i = 0; i <= n; i++) {
        float a = a0 + (a1 - a0) * i / n;
        pn_path_point(p, cx + (float)cos(a) * r, cy + (float)sin(a) * r);
    }
}

void pn_path_round(pn_path *p, float x, float y, float w, float h, float r) {
    const float H = 1.57079633f;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r <= 0) { pn_path_rect(p, x, y, w, h); return; }
    arc(p, x + w - r, y + r, r, -H, 0);
    arc(p, x + w - r, y + h - r, r, 0, H);
    arc(p, x + r, y + h - r, r, H, 2 * H);
    arc(p, x + r, y + r, r, 2 * H, 3 * H);
    pn_path_close(p);
}

void pn_path_ellipse(pn_path *p, float cx, float cy, float rx, float ry, int reverse) {
    int i, n = segs(rx > ry ? rx : ry);
    for (i = 0; i < n; i++) {
        float a = 6.28318531f * i / n * (reverse ? -1 : 1);
        pn_path_point(p, cx + (float)cos(a) * rx, cy + (float)sin(a) * ry);
    }
    pn_path_close(p);
}

void pn_path_ring(pn_path *p, float cx, float cy, float r, float width) {
    pn_path_ellipse(p, cx, cy, r + width / 2, r + width / 2, 0);
    pn_path_ellipse(p, cx, cy, r - width / 2, r - width / 2, 1);
}

void pn_path_line(pn_path *p, float x0, float y0, float x1, float y1, float width) {
    float dx = x1 - x0, dy = y1 - y0, l = (float)sqrt(dx * dx + dy * dy), nx, ny;
    if (l <= 0) return;
    nx = -dy / l * width / 2; ny = dx / l * width / 2;
    pn_path_point(p, x0 + nx, y0 + ny); pn_path_point(p, x1 + nx, y1 + ny);
    pn_path_point(p, x1 - nx, y1 - ny); pn_path_point(p, x0 - nx, y0 - ny);
    pn_path_close(p);
}

/* ---- filling ---------------------------------------------------------------------------------------------------- */
typedef struct { float x; int dir; } cross;

static int cmp_cross(const void *a, const void *b) {
    float d = ((const cross *)a)->x - ((const cross *)b)->x;
    return d < 0 ? -1 : d > 0 ? 1 : 0;
}

/* adds coverage w to [x0, x1) of the row, with the partial pixels at the ends */
static void span(float *row, int w, float x0, float x1, float wgt) {
    int i0, i1, i;
    if (x0 < 0) x0 = 0;
    if (x1 > w) x1 = (float)w;
    if (x1 <= x0) return;
    i0 = (int)x0; i1 = (int)x1;
    if (i0 == i1) { row[i0] += (x1 - x0) * wgt; return; }
    row[i0] += (i0 + 1 - x0) * wgt;
    for (i = i0 + 1; i < i1; i++) row[i] += wgt;
    if (i1 < w) row[i1] += (x1 - i1) * wgt;
}

void pn_fill(pn_image *im, const pn_path *p, const pn_paint *paint) {
    float ymin = 1e9f, ymax = -1e9f, *row;
    cross *cr;
    int i, y, s, c, y0, y1;
    if (p->n < 3 || !p->nc) return;
    for (i = 0; i < p->n; i++) { if (p->y[i] < ymin) ymin = p->y[i]; if (p->y[i] > ymax) ymax = p->y[i]; }
    y0 = (int)floor(ymin); y1 = (int)ceil(ymax);
    if (y0 < 0) y0 = 0;
    if (y1 > im->h) y1 = im->h;
    row = (float *)malloc(sizeof *row * (im->w + 1));
    cr = (cross *)malloc(sizeof *cr * p->n);
    if (!row || !cr) { free(row); free(cr); return; }
    for (y = y0; y < y1; y++) {
        int xa = im->w, xb = -1;
        memset(row, 0, sizeof *row * (im->w + 1));
        for (s = 0; s < SUB; s++) {
            float sy = y + (s + 0.5f) / SUB;
            int nc = 0, start = 0, wind = 0;
            for (c = 0; c < p->nc; c++) {
                int e, end = p->end[c];
                for (e = start; e < end; e++) {
                    int f = e + 1 < end ? e + 1 : start;
                    float ax = p->x[e], ay = p->y[e], bx = p->x[f], by = p->y[f];
                    if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) {
                        cr[nc].x = ax + (sy - ay) / (by - ay) * (bx - ax);
                        cr[nc].dir = by > ay ? 1 : -1;
                        nc++;
                    }
                }
                start = end;
            }
            qsort(cr, nc, sizeof *cr, cmp_cross);
            for (c = 0; c < nc; c++) {
                int was = wind;
                wind += cr[c].dir;
                if (was == 0 && wind != 0 && c + 1 < nc) {
                    int k = c + 1, w2 = wind;
                    while (k < nc) { w2 += cr[k].dir; if (w2 == 0) break; k++; }
                    if (k < nc) {
                        span(row, im->w, cr[c].x, cr[k].x, 1.0f / SUB);
                        if ((int)cr[c].x < xa) xa = (int)cr[c].x;
                        if ((int)cr[k].x > xb) xb = (int)cr[k].x;
                        wind = 0; c = k;
                    }
                }
            }
        }
        if (xa < 0) xa = 0;
        if (xb >= im->w) xb = im->w - 1;
        for (i = xa; i <= xb; i++) {
            float cov = row[i], col[4];
            if (cov <= 0.001f) continue;
            if (cov > 1) cov = 1;
            color_at(paint, i + 0.5f, y + 0.5f, col);
            blend(im->px + ((size_t)y * im->w + i) * 4, col, cov);
        }
    }
    free(row); free(cr);
}

void pn_fill_rect(pn_image *im, float x, float y, float w, float h, const pn_paint *paint) {
    pn_path p;
    pn_path_begin(&p); pn_path_rect(&p, x, y, w, h); pn_fill(im, &p, paint);
}

void pn_fill_circle(pn_image *im, float cx, float cy, float r, const pn_paint *paint) {
    pn_path p;
    pn_path_begin(&p); pn_path_ellipse(&p, cx, cy, r, r, 0); pn_fill(im, &p, paint);
}

void pn_blit_mask(pn_image *im, const unsigned char *mask, int mw, int mh, int stride, float x, float y, float s,
                  unsigned rgb, float alpha) {
    int X0 = (int)floor(x), Y0 = (int)floor(y), X1 = (int)ceil(x + mw * s), Y1 = (int)ceil(y + mh * s), i, j;
    float col[4];
    set_rgba(col, rgb, alpha);
    if (X0 < 0) X0 = 0;
    if (Y0 < 0) Y0 = 0;
    if (X1 > im->w) X1 = im->w;
    if (Y1 > im->h) Y1 = im->h;
    for (j = Y0; j < Y1; j++) for (i = X0; i < X1; i++) {
        /* the mask sampled at the pixel's center, bilinear */
        float u = (i + 0.5f - x) / s - 0.5f, v = (j + 0.5f - y) / s - 0.5f, fu, fv, a, b, c2, d;
        int iu = (int)floor(u), iv = (int)floor(v);
        fu = u - iu; fv = v - iv;
#define M(xx, yy) ((xx) >= 0 && (yy) >= 0 && (xx) < mw && (yy) < mh ? mask[(yy) * stride + (xx)] / 255.0f : 0.0f)
        a = M(iu, iv); b = M(iu + 1, iv); c2 = M(iu, iv + 1); d = M(iu + 1, iv + 1);
#undef M
        {
            float cov = (a * (1 - fu) + b * fu) * (1 - fv) + (c2 * (1 - fu) + d * fu) * fv;
            if (cov > 0.002f) blend(im->px + ((size_t)j * im->w + i) * 4, col, cov);
        }
    }
}
