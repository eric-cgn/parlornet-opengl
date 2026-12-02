/* ParlorNet Play's core: drawing, through OpenGL 1.1's core (pn_gl.h). See gfx.h.
 *
 * Every texture is painted here with the painter (paint.c), RGBA with power-of-two sides up to 1024, its picture
 * inside a one-pixel gutter that copies its edge, so CLAMP and the linear filter never reach past it. Text is quads
 * from a glyph atlas, which the platform rasterizes once for each size and weight. A board's painted top bigger
 * than 1022 pixels is cut into several textures, each drawn as its own quad. Lighting is two directional lights
 * per vertex: a key light from the upper left and a weak one from straight above, over an ambient term. As in 1.1
 * the specular term is added before texturing, so only what has no texture over it shines: checkers, tiles and
 * dice around their marks. A painted board is matte. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "pn_gl.h"
#include "platform.h"
#include "gfx.h"
#include "text.h"

#define PI 3.14159265f
static int maxtex = 1024;               /* the card's largest texture side, at most 1024: a limit of the card, not a quality step */
#define FOV (28.0f * PI / 180.0f)

/* ---- small math ---------------------------------------------------------------------------------------------- */
typedef float m4[16];
static void ident(float *m) { memset(m, 0, 16 * sizeof *m); m[0] = m[5] = m[10] = m[15] = 1; }
static void mul(const float *a, const float *b, float *o) {
    float t[16];
    int c, r, k;
    for (c = 0; c < 4; c++) for (r = 0; r < 4; r++) {
        float s = 0;
        for (k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k];
        t[c * 4 + r] = s;
    }
    memcpy(o, t, sizeof t);
}
static void translate(float *m, float x, float y, float z) { ident(m); m[12] = x; m[13] = y; m[14] = z; }
static void scalem(float *m, float x, float y, float z) { ident(m); m[0] = x; m[5] = y; m[10] = z; }
static void axis_angle(float *m, float x, float y, float z, float a) {
    float l = (float)sqrt(x * x + y * y + z * z), c = (float)cos(a), s = (float)sin(a), t = 1 - c;
    if (l <= 0) l = 1;
    x /= l; y /= l; z /= l;
    ident(m);
    m[0] = t * x * x + c; m[1] = t * x * y + s * z; m[2] = t * x * z - s * y;
    m[4] = t * x * y - s * z; m[5] = t * y * y + c; m[6] = t * y * z + s * x;
    m[8] = t * x * z + s * y; m[9] = t * y * z - s * x; m[10] = t * z * z + c;
}
static void persp(float *m, float fovy, float asp, float n, float f) {
    float t = 1.0f / (float)tan(fovy / 2);
    memset(m, 0, 16 * sizeof *m);
    m[0] = t / asp; m[5] = t; m[10] = (f + n) / (n - f); m[11] = -1; m[14] = 2 * f * n / (n - f);
}
static void norm3(float *v) { float l = (float)sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; } }
static void look_at(float *m, const float *e, const float *c) {
    float z[3], x[3], y[3], up[3] = {0, 1, 0};
    z[0] = e[0] - c[0]; z[1] = e[1] - c[1]; z[2] = e[2] - c[2]; norm3(z);
    x[0] = up[1] * z[2] - up[2] * z[1]; x[1] = up[2] * z[0] - up[0] * z[2]; x[2] = up[0] * z[1] - up[1] * z[0]; norm3(x);
    y[0] = z[1] * x[2] - z[2] * x[1]; y[1] = z[2] * x[0] - z[0] * x[2]; y[2] = z[0] * x[1] - z[1] * x[0];
    ident(m);
    m[0] = x[0]; m[4] = x[1]; m[8] = x[2];
    m[1] = y[0]; m[5] = y[1]; m[9] = y[2];
    m[2] = z[0]; m[6] = z[1]; m[10] = z[2];
    m[12] = -(x[0] * e[0] + x[1] * e[1] + x[2] * e[2]);
    m[13] = -(y[0] * e[0] + y[1] * e[1] + y[2] * e[2]);
    m[14] = -(z[0] * e[0] + z[1] * e[1] + z[2] * e[2]);
}
static int invert(const float *a, float *o) {
    float b00 = a[0] * a[5] - a[1] * a[4], b01 = a[0] * a[6] - a[2] * a[4], b02 = a[0] * a[7] - a[3] * a[4];
    float b03 = a[1] * a[6] - a[2] * a[5], b04 = a[1] * a[7] - a[3] * a[5], b05 = a[2] * a[7] - a[3] * a[6];
    float b06 = a[8] * a[13] - a[9] * a[12], b07 = a[8] * a[14] - a[10] * a[12], b08 = a[8] * a[15] - a[11] * a[12];
    float b09 = a[9] * a[14] - a[10] * a[13], b10 = a[9] * a[15] - a[11] * a[13], b11 = a[10] * a[15] - a[11] * a[14];
    float det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
    if (det == 0) { ident(o); return -1; }
    det = 1 / det;
    o[0] = (a[5] * b11 - a[6] * b10 + a[7] * b09) * det; o[1] = (a[2] * b10 - a[1] * b11 - a[3] * b09) * det;
    o[2] = (a[13] * b05 - a[14] * b04 + a[15] * b03) * det; o[3] = (a[10] * b04 - a[9] * b05 - a[11] * b03) * det;
    o[4] = (a[6] * b08 - a[4] * b11 - a[7] * b07) * det; o[5] = (a[0] * b11 - a[2] * b08 + a[3] * b07) * det;
    o[6] = (a[14] * b02 - a[12] * b05 - a[15] * b01) * det; o[7] = (a[8] * b05 - a[10] * b02 + a[11] * b01) * det;
    o[8] = (a[4] * b10 - a[5] * b08 + a[7] * b06) * det; o[9] = (a[1] * b08 - a[0] * b10 - a[3] * b06) * det;
    o[10] = (a[12] * b04 - a[13] * b02 + a[15] * b00) * det; o[11] = (a[9] * b02 - a[8] * b04 - a[11] * b00) * det;
    o[12] = (a[5] * b07 - a[4] * b09 - a[6] * b06) * det; o[13] = (a[0] * b09 - a[1] * b07 + a[2] * b06) * det;
    o[14] = (a[13] * b01 - a[12] * b03 - a[14] * b00) * det; o[15] = (a[8] * b03 - a[9] * b01 + a[10] * b00) * det;
    return 0;
}
static void xform(const float *m, const float *p, float *o) {
    float x = p[0], y = p[1], z = p[2], w = m[3] * x + m[7] * y + m[11] * z + m[15];
    o[0] = (m[0] * x + m[4] * y + m[8] * z + m[12]) / w;
    o[1] = (m[1] * x + m[5] * y + m[9] * z + m[13]) / w;
    o[2] = (m[2] * x + m[6] * y + m[10] * z + m[14]) / w;
}
void gx_quat(float ax, float ay, float az, float a, float *q) {
    float l = (float)sqrt(ax * ax + ay * ay + az * az), s = (float)sin(a / 2);
    if (l <= 0) l = 1;
    q[0] = ax / l * s; q[1] = ay / l * s; q[2] = az / l * s; q[3] = (float)cos(a / 2);
}
void gx_qmul(const float *a, const float *b, float *o) {
    float t[4];
    t[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    t[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    t[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    t[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    memcpy(o, t, sizeof t);
}
static void qmat(const float *q, float *m) {
    float x = q[0], y = q[1], z = q[2], w = q[3];
    ident(m);
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y + z * w); m[2] = 2 * (x * z - y * w);
    m[4] = 2 * (x * y - z * w); m[5] = 1 - 2 * (x * x + z * z); m[6] = 2 * (y * z + x * w);
    m[8] = 2 * (x * z + y * w); m[9] = 2 * (y * z - x * w); m[10] = 1 - 2 * (x * x + y * y);
}
/* faces: 1 +z, 6 -z, 2 +x, 5 -x, 3 +y, 4 -y in the die's own axes */
void gx_die_face(int n, float spin, float *q) {
    float f[4] = {0, 0, 0, 1}, s[4];
    switch (n) {
    case 2: gx_quat(0, 1, 0, -PI / 2, f); break;
    case 3: gx_quat(1, 0, 0, PI / 2, f); break;
    case 4: gx_quat(1, 0, 0, -PI / 2, f); break;
    case 5: gx_quat(0, 1, 0, PI / 2, f); break;
    case 6: gx_quat(1, 0, 0, PI, f); break;
    default: break;
    }
    gx_quat(0, 0, 1, spin, s);
    gx_qmul(s, f, q);
}

unsigned gx_shade(unsigned c, float t) {
    int k, out = 0;
    for (k = 16; k >= 0; k -= 8) {
        float v = ((c >> k) & 255) / 255.0f;
        v = t > 0 ? v + (1 - v) * t : v * (1 + t);
        out |= (int)(v * 255 + 0.5f) << k;
    }
    return (unsigned)out;
}
unsigned gx_mix(unsigned a, unsigned b, float t) {
    int k, out = 0;
    for (k = 16; k >= 0; k -= 8) {
        float x = ((a >> k) & 255), y = ((b >> k) & 255);
        out |= (int)(x + (y - x) * t + 0.5f) << k;
    }
    return (unsigned)out;
}
static void rgb(unsigned c, float *o) { o[0] = ((c >> 16) & 255) / 255.0f; o[1] = ((c >> 8) & 255) / 255.0f; o[2] = (c & 255) / 255.0f; }
static void color(unsigned c, float a) { float v[3]; rgb(c, v); glColor4f(v[0], v[1], v[2], a); }
static int pot(int n) { int p = 1; while (p < n && p < maxtex) p *= 2; return p; }

static int detail = GX_HIGH;
static int want_detail = -1;
static int large, want_large = -1;      /* Large textures (gfx.h) */
int gx_detail(void) { return want_detail >= 0 ? want_detail : detail; }
int gx_large(void) { return want_large >= 0 ? want_large : large; }

/* ---- meshes ------------------------------------------------------------------------------------------------------
 * Each vertex: position (3), normal (3), uv (2), and a tag: 1 on a disc's upper half and a box's top. The
 * triangles are kept in two runs, the untagged then the tagged, so either part can be drawn alone. */
typedef struct {
    float *v;
    unsigned short *i;
    int nv, n0, n1;
    float lo[3], hi[3];         /* the box round its vertices */
} mesh;
typedef struct { float *v; int nv, cap; unsigned short *i; int ni, icap; } builder;
static void bv(builder *b, float x, float y, float z, float nx, float ny, float nz, float u, float w, float tag) {
    float *p;
    if (b->nv == b->cap) { b->cap = b->cap ? b->cap * 2 : 256; b->v = (float *)realloc(b->v, b->cap * 9 * sizeof *b->v); }
    p = b->v + b->nv++ * 9;
    p[0] = x; p[1] = y; p[2] = z; p[3] = nx; p[4] = ny; p[5] = nz; p[6] = u; p[7] = w; p[8] = tag;
}
static void bi(builder *b, int a, int c, int d) {
    if (b->ni + 3 > b->icap) { b->icap = b->icap ? b->icap * 2 : 384; b->i = (unsigned short *)realloc(b->i, b->icap * sizeof *b->i); }
    b->i[b->ni++] = (unsigned short)a; b->i[b->ni++] = (unsigned short)c; b->i[b->ni++] = (unsigned short)d;
}
static void finish(builder *b, mesh *m) {
    int t, k = 0, n0 = 0;
    m->i = (unsigned short *)malloc((b->ni ? b->ni : 1) * sizeof *m->i);
    for (t = 0; t < b->ni; t += 3) if (b->v[b->i[t] * 9 + 8] < 0.5f) { memcpy(m->i + k, b->i + t, 3 * sizeof *m->i); k += 3; }
    n0 = k;
    for (t = 0; t < b->ni; t += 3) if (b->v[b->i[t] * 9 + 8] >= 0.5f) { memcpy(m->i + k, b->i + t, 3 * sizeof *m->i); k += 3; }
    m->v = b->v; m->nv = b->nv; m->n0 = n0; m->n1 = k - n0;
    for (t = 0; t < 3; t++) { m->lo[t] = 1e9f; m->hi[t] = -1e9f; }
    for (k = 0; k < b->nv; k++) for (t = 0; t < 3; t++) { float x = b->v[k * 9 + t]; if (x < m->lo[t]) m->lo[t] = x; if (x > m->hi[t]) m->hi[t] = x; }
    free(b->i);
}
/* a rounded box of half sizes hx, hy, hz and corner r; atlas: a die's faces in an image of 1024 by 512, in cells of
 * 256 whose pictures are 254 inside a gutter */
static void rounded_box(mesh *m, float hx, float hy, float hz, float r, int n, int atlas) {
    static const float F[6][10] = {  /* normal, u axis, v axis, die face */
        {0, 0, 1, 1, 0, 0, 0, -1, 0, 1}, {0, 0, -1, 1, 0, 0, 0, 1, 0, 6}, {1, 0, 0, 0, 1, 0, 0, 0, -1, 2},
        {-1, 0, 0, 0, -1, 0, 0, 0, -1, 5}, {0, 1, 0, -1, 0, 0, 0, 0, -1, 3}, {0, -1, 0, 1, 0, 0, 0, 0, -1, 4}};
    builder b;
    float h[3], in[3];
    int f, i, j, k;
    memset(&b, 0, sizeof b);
    h[0] = hx; h[1] = hy; h[2] = hz;
    in[0] = hx - r; in[1] = hy - r; in[2] = hz - r;
    for (f = 0; f < 6; f++) {
        int base = b.nv, face = (int)F[f][9];
        for (j = 0; j <= n; j++) for (i = 0; i <= n; i++) {
            float u = (float)i / n * 2 - 1, w = (float)j / n * 2 - 1, p[3], q[3], nn[3], uu = (float)i / n, vv = (float)j / n;
            for (k = 0; k < 3; k++) p[k] = (F[f][k] + F[f][3 + k] * u + F[f][6 + k] * w) * h[k];
            for (k = 0; k < 3; k++) q[k] = p[k] < -in[k] ? -in[k] : p[k] > in[k] ? in[k] : p[k];
            for (k = 0; k < 3; k++) nn[k] = p[k] - q[k];
            if (fabs(nn[0]) + fabs(nn[1]) + fabs(nn[2]) == 0) { nn[0] = F[f][0]; nn[1] = F[f][1]; nn[2] = F[f][2]; }
            norm3(nn);
            if (atlas) { int d = face - 1; uu = ((d % 3) * 256 + 1 + uu * 254) / 1024; vv = ((d / 3) * 256 + 1 + vv * 254) / 512; }
            bv(&b, q[0] + nn[0] * r, q[1] + nn[1] * r, q[2] + nn[2] * r, nn[0], nn[1], nn[2], uu, vv, face == 1 ? 1.0f : 0.0f);
        }
        for (j = 0; j < n; j++) for (i = 0; i < n; i++) {
            int a = base + j * (n + 1) + i, c = a + n + 1;
            bi(&b, a, c, a + 1); bi(&b, a + 1, c, c + 1);
        }
    }
    finish(&b, m);
}
/* a disc of radius 1 and height 1 with rounded edges (bevel bv0): tag 1 on its upper half */
static void disc_mesh(mesh *m, int seg, int A, float bev) {
    float prof[2][9][5];
    int np[2], s, k, i, j;
    builder b;
    memset(&b, 0, sizeof b);
    np[0] = 0;
    prof[0][np[0]][0] = 0; prof[0][np[0]][1] = 0; prof[0][np[0]][2] = 0; prof[0][np[0]][3] = -1; np[0]++;
    for (k = 0; k <= A; k++) {
        float a = -PI / 2 + (float)k / A * PI / 2;
        prof[0][np[0]][0] = 1 - bev + bev * (float)cos(a); prof[0][np[0]][1] = bev + bev * (float)sin(a);
        prof[0][np[0]][2] = (float)cos(a); prof[0][np[0]][3] = (float)sin(a); np[0]++;
    }
    prof[0][np[0]][0] = 1; prof[0][np[0]][1] = 0.5f; prof[0][np[0]][2] = 1; prof[0][np[0]][3] = 0; np[0]++;
    np[1] = 0;
    prof[1][np[1]][0] = 1; prof[1][np[1]][1] = 0.5f; prof[1][np[1]][2] = 1; prof[1][np[1]][3] = 0; np[1]++;
    for (k = 0; k <= A; k++) {
        float a = (float)k / A * PI / 2;
        prof[1][np[1]][0] = 1 - bev + bev * (float)cos(a); prof[1][np[1]][1] = 1 - bev + bev * (float)sin(a);
        prof[1][np[1]][2] = (float)cos(a); prof[1][np[1]][3] = (float)sin(a); np[1]++;
    }
    prof[1][np[1]][0] = 0; prof[1][np[1]][1] = 1; prof[1][np[1]][2] = 0; prof[1][np[1]][3] = 1; np[1]++;
    for (s = 0; s < 2; s++) {
        int base = b.nv;
        for (k = 0; k < np[s]; k++) for (i = 0; i <= seg; i++) {
            float t = (float)i / seg * 2 * PI, c = (float)cos(t), sn = (float)sin(t), *p = prof[s][k];
            bv(&b, p[0] * c, p[0] * sn, p[1], p[2] * c, p[2] * sn, p[3], 0.5f + 0.5f * p[0] * c, 0.5f - 0.5f * p[0] * sn, (float)s);
        }
        for (j = 0; j < np[s] - 1; j++) for (i = 0; i < seg; i++) {
            int a = base + j * (seg + 1) + i, c = a + seg + 1;
            bi(&b, a, a + 1, c); bi(&b, a + 1, c + 1, c);
        }
    }
    finish(&b, m);
}
/* the lowest detail's disc: a prism of seg sides, flat faces, no bevel; the top (tagged) is a fan, the sides are quads each
 * with its own normal, and the bottom is a fan for a disc that turns over */
static void disc_low(mesh *m, int seg) {
    builder b;
    int i, base, c;
    memset(&b, 0, sizeof b);
    base = b.nv;
    bv(&b, 0, 0, 1, 0, 0, 1, 0.5f, 0.5f, 1);
    for (i = 0; i < seg; i++) {
        float t = (float)i / seg * 2 * PI;
        bv(&b, (float)cos(t), (float)sin(t), 1, 0, 0, 1, 0.5f + 0.5f * (float)cos(t), 0.5f - 0.5f * (float)sin(t), 1);
    }
    for (i = 0; i < seg; i++) bi(&b, base, base + 1 + i, base + 1 + (i + 1) % seg);
    for (i = 0; i < seg; i++) {
        float t0 = (float)i / seg * 2 * PI, t1 = (float)(i + 1) / seg * 2 * PI, tm = (t0 + t1) / 2, nx = (float)cos(tm), ny = (float)sin(tm);
        c = b.nv;
        bv(&b, (float)cos(t0), (float)sin(t0), 0, nx, ny, 0, 0.5f, 0.5f, 0);
        bv(&b, (float)cos(t1), (float)sin(t1), 0, nx, ny, 0, 0.5f, 0.5f, 0);
        bv(&b, (float)cos(t1), (float)sin(t1), 1, nx, ny, 0, 0.5f, 0.5f, 0);
        bv(&b, (float)cos(t0), (float)sin(t0), 1, nx, ny, 0, 0.5f, 0.5f, 0);
        bi(&b, c, c + 1, c + 2); bi(&b, c, c + 2, c + 3);
    }
    base = b.nv;
    bv(&b, 0, 0, 0, 0, 0, -1, 0.5f, 0.5f, 0);
    for (i = 0; i < seg; i++) {
        float t = (float)i / seg * 2 * PI;
        bv(&b, (float)cos(t), (float)sin(t), 0, 0, 0, -1, 0.5f, 0.5f, 0);
    }
    for (i = 0; i < seg; i++) bi(&b, base, base + 1 + (i + 1) % seg, base + 1 + i);
    finish(&b, m);
}
/* a landscape seen side-on (Cannon Fire): the surface through (i + 0.5, hs[i]) */
static void terrain_mesh(mesh *m, const float *hs, int n, float d, float band, float bottom) {
    builder b;
    int i, base;
    float bot = -bottom;
    memset(&b, 0, sizeof b);
#define QUAD(ax, ay, az, bx, by, bz, cx, cy, cz, dx, dy, dz, nx, ny, nz, tag) \
    base = b.nv; bv(&b, ax, ay, az, nx, ny, nz, 0, 0, tag); bv(&b, bx, by, bz, nx, ny, nz, 0, 0, tag); \
    bv(&b, cx, cy, cz, nx, ny, nz, 0, 0, tag); bv(&b, dx, dy, dz, nx, ny, nz, 0, 0, tag); \
    bi(&b, base, base + 1, base + 2); bi(&b, base, base + 2, base + 3)
    for (i = -1; i < n; i++) {
        float ax = i < 0 ? 0 : i + 0.5f, ay = hs[i < 0 ? 0 : i], bx = i + 1 < n ? i + 1.5f : (float)n, by = hs[i + 1 < n ? i + 1 : n - 1];
        float ab = ay - band < bot ? bot : ay - band, bb = by - band < bot ? bot : by - band, nn[3];
        QUAD(ax, bot, d, bx, bot, d, bx, bb, d, ax, ab, d, 0, 0, 1, 0);
        QUAD(ax, ab, d, bx, bb, d, bx, by, d, ax, ay, d, 0, 0, 1, 1);
        nn[0] = -(by - ay); nn[1] = bx - ax; nn[2] = 0; norm3(nn);
        QUAD(ax, ay, d, bx, by, d, bx, by, 0, ax, ay, 0, nn[0], nn[1], nn[2], 1);
    }
    QUAD(0, bot, d, 0, hs[0], d, 0, hs[0], 0, 0, bot, 0, -1, 0, 0, 0);
    QUAD((float)n, bot, 0, (float)n, hs[n - 1], 0, (float)n, hs[n - 1], d, (float)n, bot, d, 1, 0, 0, 0);
#undef QUAD
    finish(&b, m);
}
static void quad_mesh(mesh *m) {
    builder b;
    memset(&b, 0, sizeof b);
    bv(&b, -0.5f, -0.5f, 0, 0, 0, 1, 0, 1, 1); bv(&b, 0.5f, -0.5f, 0, 0, 0, 1, 1, 1, 1);
    bv(&b, 0.5f, 0.5f, 0, 0, 0, 1, 1, 0, 1); bv(&b, -0.5f, 0.5f, 0, 0, 0, 1, 0, 0, 1);
    bi(&b, 0, 1, 2); bi(&b, 0, 2, 3);
    finish(&b, m);
}
static void free_mesh(mesh *m) { free(m->v); free(m->i); m->v = 0; m->i = 0; }

/* boxes of the same sizes share a mesh */
#define BOXES 48
static struct { float k[4]; mesh m; int used; } boxes[BOXES];
static mesh m_quad, m_disc, m_disc2, m_die, m_terrain;
static int disc_lod;                    /* 1: a scene with many discs uses the coarser disc (high detail) */
static char terrain_key[64];
static int frame_no;

static mesh *box_mesh(float hx, float hy, float hz, float r) {
    int i, old = 0;
    float k[4];
    k[0] = hx; k[1] = hy; k[2] = hz; k[3] = r;
    if (r > hx) r = hx;
    if (r > hy) r = hy;
    if (r > hz) r = hz;
    for (i = 0; i < BOXES; i++) {
        if (boxes[i].m.v && !memcmp(boxes[i].k, k, sizeof k)) { boxes[i].used = frame_no; return &boxes[i].m; }
        if (boxes[i].used < boxes[old].used) old = i;
    }
    for (i = 0; i < BOXES; i++) if (!boxes[i].m.v) { old = i; break; }
    free_mesh(&boxes[old].m);
    memcpy(boxes[old].k, k, sizeof k);
    if (detail == GX_LOW) rounded_box(&boxes[old].m, hx, hy, hz, r, 2, 0);
    else rounded_box(&boxes[old].m, hx, hy, hz, r, 3, 0);
    boxes[old].used = frame_no;
    return &boxes[old].m;
}

/* ---- what a frame costs ------------------------------------------------------------------------------------------ */
static gx_stats cur_st, last_st;
static long tex_held;
static float run_k = 1;
const gx_stats *gx_stats_last(void) { return &last_st; }
static void count(long calls, long verts, long tris, double px) { cur_st.calls += calls; cur_st.verts += verts; cur_st.tris += tris; cur_st.px += (long)px; }
static void count_lit(long n) { cur_st.lit += n; }
static void count_kind(int kind, long calls) { if (kind == 0) cur_st.text_calls += (int)calls; else if (kind == 1) cur_st.rect_calls += (int)calls; else cur_st.mesh_calls += (int)calls; }

/* ---- textures: painted once, kept while used ---------------------------------------------------------------------- */
#define TEXES 512
typedef struct { char key[80]; GLuint id; int used; float su, sv, ou, ov; long bytes; int w, h; int sheet, gen, yo; } tex;  /* the picture's place in it */
static tex texes[TEXES];
static long last_up;
static int last_w, last_h;
static int half_image(pn_image *im);
/* A texture from an image. When the card says it is out of memory for it, the picture is made smaller, a half at a time,
 * and offered again, so a picture is drawn smaller rather than not at all. */
static GLuint upload(const pn_image *im0) {
    GLuint id;
    pn_image cur;
    int wide = large && detail == GX_HIGH, bpp = wide ? 4 : 2, tries = 0, owned = 0;
    const pn_image *im = im0;
    for (;;) {
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glGetError();
        glTexImage2D(GL_TEXTURE_2D, 0, wide ? GL_RGBA : GL_RGBA4, im->w, im->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im->px);
        if (glGetError() == GL_NO_ERROR || tries == 4 || im->w < 4 || im->h < 4) break;
        glDeleteTextures(1, &id);
        if (!owned) {
            if (pn_image_new(&cur, im0->w, im0->h)) break;
            memcpy(cur.px, im0->px, (size_t)im0->w * im0->h * 4);
            owned = 1;
            im = &cur;
        }
        if (half_image(&cur)) break;
        tries++;
    }
    last_up = (long)im->w * im->h * bpp;
    last_w = im->w; last_h = im->h;
    tex_held += last_up;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    if (owned) pn_image_free(&cur);
    return id;
}
/* ---- the sheets of the lowest detail ------------------------------------------------------------------------------------
 * At the lowest detail every picture, every string of text and a white texel for flat colors live in a few shared
 * textures, so that a whole screen is drawn from a few textures and in a few calls. A sheet of pictures is 512 by 256
 * at 16 bits (0.25 MB), at most five of them, and a sheet of text is 512 by 512 at 4 bits (0.125 MB), at most three. A
 * picture takes a rectangle (its gutter in it) from a shelf. When the sheets are full the next frame begins with them
 * empty and everything is painted again. */
static int sheet_w = 512, sheet_hc = 256, sheet_ht = 512;     /* a sheet's width, and its height for pictures and for text */
#define SHEET sheet_w
#define SHEET_HC sheet_hc
#define SHEET_HT sheet_ht
#define LOW_BIG (sheet_w >= 512)          /* the sheets are as large as they are meant to be: the pictures are twice as wide and as high as on a card that makes them smaller */
/* how much of a picture's power-of-two size Low keeps, in eighths: a half, and five eighths with large textures, so a picture is a quarter as wide and as high again */
#define LOW_EIGHTHS (large && LOW_BIG ? 5 : 4)
#define NSHEET 8
#define NCOLOR 5
#define NTEXT 3
#define FREES 256
enum { SH_COLOR = 0, SH_TEXT };         /* a sheet of pictures (RGBA at 16 bits) or of text (coverage at 4 bits) */
typedef struct { int x, y, w, h; } frect;
typedef struct { GLuint id; int kind, nfr; frect fr[FREES]; } sheet_t;
static sheet_t sheets[NSHEET];
static int nsheets, sheet_gen = 1, sheet_failed;
static long sheet_used;                 /* bytes given out */
static float white_u, white_v;
static void sheet_params(void) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
}
/* rgba: w by h texels of 4 bytes for a sheet of pictures, of 1 byte (the coverage) for a sheet of text */
static void sheet_put(int si, int x, int y, int w, int h, const unsigned char *px) {
    glBindTexture(GL_TEXTURE_2D, sheets[si].id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, sheets[si].kind == SH_TEXT ? GL_ALPHA : GL_RGBA, GL_UNSIGNED_BYTE, px);
}
/* each sheet of pictures has a white texel in its corner, a 4 by 4 square, for the flat colors drawn from the same texture */
static void sheet_start(int s) {
    sheets[s].nfr = 1;
    sheets[s].fr[0].x = 0; sheets[s].fr[0].y = 0; sheets[s].fr[0].w = SHEET; sheets[s].fr[0].h = sheets[s].kind == SH_TEXT ? SHEET_HT : SHEET_HC;
    if (sheets[s].kind == SH_COLOR) {
        /* the white texel takes the corner */
        unsigned char white[4 * 4 * 4];
        frect *f = &sheets[s].fr[0];
        memset(white, 255, sizeof white);
        sheets[s].fr[1].x = 4; sheets[s].fr[1].y = 0; sheets[s].fr[1].w = f->w - 4; sheets[s].fr[1].h = 4;
        f->y = 4; f->h -= 4;
        sheets[s].nfr = 2;
        sheet_put(s, 0, 0, 4, 4, white);
        white_u = 2.0f / SHEET; white_v = 2.0f / SHEET_HC;
    }
}
static int sheet_make(int kind) {
    sheet_t *n;
    int s = nsheets, i, same = 0;
    for (i = 0; i < nsheets; i++) if (sheets[i].kind == kind) same++;
    if (s == NSHEET || same == (kind == SH_TEXT ? NTEXT : NCOLOR)) return -1;
    n = &sheets[s];
    memset(n, 0, sizeof *n);
    n->kind = kind;
    glGenTextures(1, &n->id);
    glBindTexture(GL_TEXTURE_2D, n->id);
    glTexImage2D(GL_TEXTURE_2D, 0, kind == SH_TEXT ? GL_ALPHA4 : GL_RGBA4, SHEET, kind == SH_TEXT ? SHEET_HT : SHEET_HC, 0, kind == SH_TEXT ? GL_ALPHA : GL_RGBA, GL_UNSIGNED_BYTE, 0);
    sheet_params();
    nsheets = s + 1;
    sheet_start(s);
    return s;
}
static void sheet_reset(void) {
    int i;
    for (i = 0; i < nsheets; i++) sheet_start(i);
    sheet_gen++; sheet_failed = 0; sheet_used = 0;
    /* a picture that had to have a texture of its own, for lack of room, goes back into a sheet when it is drawn next */
    for (i = 0; i < TEXES; i++) if (texes[i].id && !texes[i].sheet) {
        glDeleteTextures(1, &texes[i].id); tex_held -= texes[i].bytes;
        memset(&texes[i], 0, sizeof texes[i]);
    }
}
/* the first sheet of pictures, made when there is none */
static int sheet_first(void) {
    int i;
    for (i = 0; i < nsheets; i++) if (sheets[i].kind == SH_COLOR) return i;
    return sheet_make(SH_COLOR);
}
/* a rectangle of w by h from the free rectangles of a sheet (best short side fit, the rest cut in two) */
static int sheet_alloc(int kind, int w, int h, int *si, int *px, int *py) {
    int s, k;
    if (w > SHEET || h > (kind == SH_TEXT ? SHEET_HT : SHEET_HC)) return 0;
    for (s = 0; ; s++) {
        sheet_t *sh;
        int best = -1, bscore = 1 << 30;
        if (s == nsheets) { if (sheet_make(kind) < 0) break; }
        sh = &sheets[s];
        if (sh->kind != kind) continue;
        for (k = 0; k < sh->nfr; k++) {
            int dw = sh->fr[k].w - w, dh = sh->fr[k].h - h, sc;
            if (dw < 0 || dh < 0) continue;
            sc = dw < dh ? dw : dh;
            if (sc < bscore) { bscore = sc; best = k; }
        }
        if (best >= 0) {
            frect f = sh->fr[best];
            /* it goes in the far corner of the free rectangle, so that what is left stays one piece for a large picture */
            *si = s; *px = f.x + f.w - w; *py = f.y + f.h - h;
            sh->fr[best] = sh->fr[--sh->nfr];
            /* the rest is cut in two, the way that leaves the larger piece */
            if ((long)f.w * (f.h - h) >= (long)(f.w - w) * f.h) {
                if (f.w - w > 0 && sh->nfr < FREES) { frect r; r.x = f.x; r.y = *py; r.w = f.w - w; r.h = h; sh->fr[sh->nfr++] = r; }
                if (f.h - h > 0 && sh->nfr < FREES) { frect r; r.x = f.x; r.y = f.y; r.w = f.w; r.h = f.h - h; sh->fr[sh->nfr++] = r; }
            } else {
                if (f.w - w > 0 && sh->nfr < FREES) { frect r; r.x = f.x; r.y = f.y; r.w = f.w - w; r.h = f.h; sh->fr[sh->nfr++] = r; }
                if (f.h - h > 0 && sh->nfr < FREES) { frect r; r.x = *px; r.y = f.y; r.w = w; r.h = f.h - h; sh->fr[sh->nfr++] = r; }
            }
            sheet_used += kind == SH_TEXT ? (long)w * h / 2 : (long)w * h * 2;
            return 1;
        }
    }
    sheet_failed = 1;
    return 0;
}
static void sheets_free(void) {
    int i;
    for (i = 0; i < nsheets; i++) glDeleteTextures(1, &sheets[i].id);
    nsheets = 0; sheet_gen++;
}
/* puts a picture of w by h at (ix, iy) in the image im (a one-pixel gutter round it already) into a sheet, and sets the
 * texture t to find it: the rectangle is w + 2 by h + 2 */
static int sheet_place(const pn_image *im, int w, int h, tex *t) {
    int si, x, y, r;
    unsigned char *tmp;
    if (!sheet_alloc(SH_COLOR, w + 2, h + 2, &si, &x, &y)) return 0;
    tmp = (unsigned char *)malloc((size_t)(w + 2) * (h + 2) * 4);
    if (!tmp) return 0;
    for (r = 0; r < h + 2; r++) memcpy(tmp + (size_t)r * (w + 2) * 4, im->px + (size_t)r * im->w * 4, (size_t)(w + 2) * 4);
    sheet_put(si, x, y, w + 2, h + 2, tmp);
    free(tmp);
    t->id = sheets[si].id; t->sheet = 1; t->gen = sheet_gen; t->bytes = 0; t->w = w; t->h = h;
    t->su = (float)w / SHEET; t->sv = (float)h / SHEET_HC; t->ou = (float)(x + 1) / SHEET; t->ov = (float)(y + 1) / SHEET_HC;
    return 1;
}
/* the whole image im, gutters of its own, as it is */
static int sheet_place_whole(const pn_image *im, tex *t) {
    int si, x, y;
    if (!sheet_alloc(SH_COLOR, im->w, im->h, &si, &x, &y)) return 0;
    sheet_put(si, x, y, im->w, im->h, im->px);
    t->id = sheets[si].id; t->sheet = 1; t->gen = sheet_gen; t->bytes = 0; t->w = im->w; t->h = im->h;
    t->su = (float)im->w / SHEET; t->sv = (float)im->h / SHEET_HC; t->ou = (float)x / SHEET; t->ov = (float)y / SHEET_HC;
    return 1;
}
static long sheets_bytes(void) {
    long n = 0;
    int i;
    for (i = 0; i < nsheets; i++) n += sheets[i].kind == SH_TEXT ? (long)SHEET * SHEET_HT / 2 : (long)SHEET * SHEET_HC * 2;
    return n;
}

static tex *tex_find(const char *key) {
    int i;
    for (i = 0; i < TEXES; i++) if (texes[i].id && !strcmp(texes[i].key, key)) {
        if (texes[i].sheet && texes[i].gen != sheet_gen) { texes[i].id = 0; continue; }
        texes[i].used = frame_no; return &texes[i];
    }
    return 0;
}
static tex *tex_slot(const char *key) {
    int i, old = -1;
    for (i = 0; i < TEXES; i++) {
        if (!texes[i].id) { old = i; break; }
        if (old < 0 || texes[i].used < texes[old].used) old = i;
    }
    if (texes[old].id && !texes[old].sheet) { glDeleteTextures(1, &texes[old].id); tex_held -= texes[old].bytes; }
    memset(&texes[old], 0, sizeof texes[old]);
    strncpy(texes[old].key, key, sizeof texes[old].key - 1);
    texes[old].used = frame_no; texes[old].su = 1; texes[old].sv = 1; texes[old].ou = 0; texes[old].ov = 0;
    return &texes[old];
}
/* A texture whose picture paint(im, ctx) paints at w by h (each at most 1022): the picture goes into a power-of-two
 * image inside a one-pixel gutter that copies its edge, and the texture matrix maps 0-1 onto the picture.
 * raw: the image is w by h already, powers of two, with gutters of its own (a die's faces). */
typedef void (*painter)(pn_image *im, void *ctx);
/* a picture painted on the color base (-1: none) is made opaque with it where the paint is clear, which is what DECAL over
 * the base color does, for the lowest detail that has no decal */
static void over_base(pn_image *im, long base) {
    int i;
    float br = ((base >> 16) & 255) / 255.0f, bg = ((base >> 8) & 255) / 255.0f, bb = (base & 255) / 255.0f;
    for (i = 0; i < im->w * im->h; i++) {
        unsigned char *p = im->px + i * 4;
        float al = p[3] / 255.0f;
        p[0] = (unsigned char)(br * 255 * (1 - al) + p[0] * al + 0.5f);
        p[1] = (unsigned char)(bg * 255 * (1 - al) + p[1] * al + 0.5f);
        p[2] = (unsigned char)(bb * 255 * (1 - al) + p[2] * al + 0.5f);
        p[3] = 255;
    }
}
/* an image of half the width and height, each pixel the mean of four */
static int half_image(pn_image *im) {
    pn_image half;
    int x, y, c;
    if (pn_image_new(&half, im->w / 2, im->h / 2)) return -1;
    for (y = 0; y < half.h; y++) for (x = 0; x < half.w; x++) for (c = 0; c < 4; c++)
        half.px[(y * half.w + x) * 4 + c] = (unsigned char)((im->px[((2 * y) * im->w + 2 * x) * 4 + c] + im->px[((2 * y) * im->w + 2 * x + 1) * 4 + c] +
            im->px[((2 * y + 1) * im->w + 2 * x) * 4 + c] + im->px[((2 * y + 1) * im->w + 2 * x + 1) * 4 + c] + 2) / 4);
    pn_image_free(im);
    *im = half;
    return 0;
}
static tex *texture_b(const char *key, int w, int h, painter paint, void *ctx, int raw, long base) {
    tex *t = tex_find(key);
    pn_image im, po;
    if (t) return t;
    if (!raw) { if (w > maxtex - 2) w = maxtex - 2; if (h > maxtex - 2) h = maxtex - 2; }
    if (detail == GX_LOW && !raw) {
        /* the lowest detail makes a picture of 256 or more across half as wide and as high, and cuts it to what a sheet holds, both sides
         * by the same factor. A smaller picture is made as at the other steps. A card whose sheets are smaller than 512 gets what Low
         * was before: a picture of 128 or more across made a quarter as wide and as high. */
        int mw = SHEET - 2, mh = SHEET_HC - 6, least = LOW_BIG ? 256 : 128, again = LOW_BIG ? 1 : 2, k;
        for (k = 0; k < again; k++) {
            if (pot(w + 2) >= least) w = pot(w + 2) * LOW_EIGHTHS / 8 - 2;
            if (pot(h + 2) >= least) h = pot(h + 2) * LOW_EIGHTHS / 8 - 2;
        }
        if (w > mw || h > mh) {
            float f = (float)mw / w < (float)mh / h ? (float)mw / w : (float)mh / h;
            w = (int)(w * f); h = (int)(h * f);
            if (w < 1) w = 1;
            if (h < 1) h = 1;
        }
    }
    if (pn_image_new(&im, w, h)) return 0;
    paint(&im, ctx);
    if (detail == GX_LOW && base >= 0) over_base(&im, base);
    t = tex_slot(key);
    while (raw && (im.w > maxtex || im.h > maxtex) && !half_image(&im)) {}
    while (raw && detail == GX_HIGH && !large && im.w > 512 && !half_image(&im)) {}      /* a die's faces of 512 by 256 at high, 1024 by 512 with large textures */
    if (raw && detail == GX_LOW) {
        /* a picture painted for a fixed grid (the dice's faces) is made in full and made smaller, to 256 by 128 */
        while (im.w > (LOW_BIG ? 256 : 128) && !half_image(&im)) {}
        if (sheet_place_whole(&im, t)) { pn_image_free(&im); return t; }
    }
    if (raw) { t->id = upload(&im); t->bytes = last_up; t->w = last_w; t->h = last_h; pn_image_free(&im); return t; }
    if (detail == GX_LOW) {
        if (pn_image_new(&po, w + 2, h + 2)) { pn_image_free(&im); t->key[0] = 0; return 0; }
        pn_image_place(&po, &im, 1, 1);
        pn_image_free(&im);
        if (sheet_place(&po, w, h, t)) { pn_image_free(&po); return t; }
        pn_image_free(&po);
        /* no room in the sheets: this picture gets a texture of its own */
        if (pn_image_new(&im, w, h)) { t->key[0] = 0; return 0; }
        paint(&im, ctx);
        if (base >= 0) over_base(&im, base);
        if (pn_image_new(&po, pot(w + 2), pot(h + 2))) { pn_image_free(&im); t->key[0] = 0; return 0; }
        pn_image_place(&po, &im, 1, 1);
        pn_image_free(&im);
    } else {
        if (pn_image_new(&po, pot(w + 2), pot(h + 2))) { pn_image_free(&im); t->key[0] = 0; return 0; }
        pn_image_place(&po, &im, 1, 1);
        pn_image_free(&im);
    }
    t->id = upload(&po);
    t->bytes = last_up; t->w = last_w; t->h = last_h;
    t->su = (float)w / po.w; t->sv = (float)h / po.h; t->ou = 1.0f / po.w; t->ov = 1.0f / po.h;
    pn_image_free(&po);
    return t;
}
static tex *texture_of(const char *key, int w, int h, painter paint, void *ctx, int raw) { return texture_b(key, w, h, paint, ctx, raw, -1); }
static tex *texture(const char *key, int w, int h, painter paint, void *ctx) { return texture_b(key, w, h, paint, ctx, 0, -1); }
/* ---- strings of text at the lowest detail ------------------------------------------------------------------------------
 * A string is drawn into a sheet from the glyphs' coverage images, once, and then a string is one rectangle. A string of
 * a size and weight is kept until the sheets are cleared. */
#define STRN 1024
typedef struct { const tx_atlas *a; char *s; unsigned h; tex t; int gen, used; } stre;
static stre strtab[STRN];
static unsigned str_hash(const tx_atlas *a, const char *s, int n) {
    unsigned h = 2166136261u ^ (unsigned)(size_t)a;
    int i;
    for (i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
    return h;
}
static const tex *str_tex(const tx_atlas *a, const char *s, int n) {
    unsigned h = str_hash(a, s, n);
    stre *e = 0;
    int ws, hh, rw, rh, i, si, x, y, r0 = -1, r1 = -1, r, c;
    unsigned char *cov;
    float pen = 0;
    /* a few places to look, the oldest one taken when none is free */
    for (i = 0; i < 8; i++) {
        stre *q = &strtab[(h + (unsigned)i) % STRN];
        if (q->s && q->a == a && q->h == h && q->gen == sheet_gen && !strncmp(q->s, s, (size_t)n) && !q->s[n]) { q->used = frame_no; return &q->t; }
        if (!e || !q->s || q->gen != sheet_gen || (e->s && e->gen == sheet_gen && q->used < e->used)) e = q;
    }
    ws = (int)ceil(tx_width(a, s, n)) + 4; hh = a->cell_h;
    if (((ws + 2 + 3) & ~3) > SHEET) return 0;
    cov = (unsigned char *)calloc((size_t)ws, (size_t)hh);
    if (!cov) return 0;
    for (i = 0; i < n; i++) {
        const tx_glyph *g = tx_glyph_of(a, (unsigned char)s[i]);
        if (s[i] != ' ') {
            int dx = (int)(pen + 0.5f);
            for (r = 0; r < hh; r++) for (c = 0; c < g->cw; c++) {
                unsigned char v = a->mask[(size_t)(g->y + r) * a->w + g->x + c];
                int col = dx + c;
                if (col >= ws || !v) continue;
                if (v > cov[(size_t)r * ws + col]) cov[(size_t)r * ws + col] = v;
                if (r0 < 0 || r < r0) r0 = r;
                if (r > r1) r1 = r;
            }
        }
        pen += g->adv;
    }
    if (r0 < 0) { r0 = 0; r1 = 0; }
    rw = (ws + 2 + 3) & ~3; rh = (r1 - r0 + 1) + 2;      /* a row of a whole number of 4-byte units, so a card left at GL's default row alignment of 4 reads it right */
    {
        /* the picture is the rows that have ink in them, a clear edge round it, in 8 bits for the card to keep in 4 */
        unsigned char *px = (unsigned char *)calloc((size_t)rw, (size_t)rh);
        if (!px) { free(cov); return 0; }
        for (r = r0; r <= r1; r++) memcpy(px + (size_t)(r - r0 + 1) * rw + 1, cov + (size_t)r * ws, (size_t)ws);
        free(cov);
        if (!sheet_alloc(SH_TEXT, rw, rh, &si, &x, &y)) { free(px); return 0; }
        sheet_put(si, x, y, rw, rh, px);
        free(px);
    }
    free(e->s);
    e->s = (char *)malloc((size_t)n + 1);
    if (!e->s) return 0;
    memcpy(e->s, s, (size_t)n); e->s[n] = 0;
    e->a = a; e->h = h; e->gen = sheet_gen; e->used = frame_no;
    memset(&e->t, 0, sizeof e->t);
    e->t.id = sheets[si].id; e->t.sheet = 1; e->t.gen = sheet_gen; e->t.w = ws; e->t.h = r1 - r0 + 1; e->t.yo = r0;
    e->t.su = (float)ws / SHEET; e->t.sv = (float)(r1 - r0 + 1) / SHEET_HT; e->t.ou = (float)(x + 1) / SHEET; e->t.ov = (float)(y + 1) / SHEET_HT;
    return &e->t;
}

void gx_invalidate(void);
static int maxtex_known;
void gx_reread_limits(void) { want_detail = detail; want_large = large; maxtex_known = 0; detail = -1; }
/* the change waits for the next frame to begin: the frame being recorded is drawn with what it was recorded with */
void gx_set_detail(int level) {
    if (level < 0) level = 0;
    if (level > GX_HIGH) level = GX_HIGH;
    want_detail = level;
}
void gx_set_large(int on) { want_large = on ? 1 : 0; }
static void apply_detail(int level, int wide) {
    int i;
    if (level == detail && wide == large) return;
    detail = level; large = wide;
    gx_invalidate();
    /* the meshes and the painted pictures are made again at the new detail, as they are wanted */
    free_mesh(&m_quad); free_mesh(&m_disc); free_mesh(&m_disc2); free_mesh(&m_die); free_mesh(&m_terrain);
    for (i = 0; i < BOXES; i++) { free_mesh(&boxes[i].m); boxes[i].used = 0; }
    terrain_key[0] = 0;
    for (i = 0; i < TEXES; i++) if (texes[i].id) {
        if (!texes[i].sheet) { glDeleteTextures(1, &texes[i].id); tex_held -= texes[i].bytes; }
        memset(&texes[i], 0, sizeof texes[i]);
    }
    sheets_free();
    for (i = 0; i < STRN; i++) { free(strtab[i].s); strtab[i].s = 0; }
    tx_set_detail(level, wide);
}
static void sweep(void) {
    int i;
    for (i = 0; i < TEXES; i++)
        if (texes[i].id && texes[i].key[0] != '#' && frame_no - texes[i].used > 600) {
            if (!texes[i].sheet) { glDeleteTextures(1, &texes[i].id); tex_held -= texes[i].bytes; }
            texes[i].id = 0;
        }
}

/* ---- the frame ------------------------------------------------------------------------------------------------------ */
static int W, H;                /* device pixels */
static float S = 1;             /* device pixels to a point */
static int flat_on;
static m4 viewm, projm, vp, inv;
static float near_, far_, asp_;
static int sr[4];               /* the last scene's rectangle, device pixels, from the top */

float gx_w(void) { return W / S; }
float gx_h(void) { return H / S; }
float gx_scale(void) { return S; }

/* the texture (or none) and how it combines; t, when given, places the picture in it */
static void use_tex(GLuint id, int decal, const tex *t) {
    glMatrixMode(GL_TEXTURE); glLoadIdentity();
    if (t && (t->ou || t->ov)) glTranslatef(t->ou, t->ov, 0);
    if (t && (t->su != 1 || t->sv != 1)) glScalef(t->su, t->sv, 1);
    glMatrixMode(GL_MODELVIEW);
    if (!id) { glDisable(GL_TEXTURE_2D); return; }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, decal ? GL_DECAL : GL_MODULATE);
}

/* ---- flat shapes ---------------------------------------------------------------------------------------------------- */
static void flat(void) {
    if (flat_on) return;
    flat_on = 1;
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_LIGHTING); glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, W, H, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisableClientState(GL_NORMAL_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
}

static float clipr[4];
static int clipped;

/* ---- the frame is recorded, then drawn --------------------------------------------------------------------------------
 * The calls of a frame draw nothing at first. Every flat shape (a rectangle, a ring, a run of glyphs, a picture) is cut
 * into triangles that carry their color at each vertex and queued, and a scene is copied. gx_end then draws it all. That
 * way the frame is known whole before any of it is drawn, which does two things.
 * A shape joins the last batch that has its texture and its clip, unless a batch queued after that one covers any of
 * the place the shape covers, which keeps the order they were called in wherever the order can be seen. A frame so makes
 * a few dozen calls where it had one for each shape. The screen is split into a grid to tell where a batch has drawn.
 * And each cell of the grid keeps a hash of what covers it, so that the next frame can be drawn only where its hash is
 * not what it was (the low detail does that, on a platform that keeps the picture from one frame to the next). */
#define NBAT 48
#define GX 48
#define GY 32
#define GWORDS ((GX * GY + 31) / 32)
typedef struct { int off, n; float bb[4]; } shp;
typedef struct {
    GLuint tex; int clipped, cr[4]; int nv, cap, kind; double px; unsigned grid[GWORDS]; float *v;
    shp *sh; int nsh, shcap;
} batch;
typedef struct {
    int kind;                               /* 0 flat batches, 1 a scene */
    batch *b; int nb;
    unsigned grid[GWORDS];                  /* the cells it may draw in */
    int X, Y, Wd, Hd; unsigned bg;          /* a scene: its rectangle, device pixels from the top, and its color */
    gx_view view; gx_item *items; int n; char *strs; int *ibox;
    float viewm[16], projm[16], vp[16], inv[16], near_, far_, asp_, ppu;
} op;
static batch bat[NBAT];
static int nbat;
static op *ops;
static int nops, opcap;
static unsigned cha[GX * GY], chb[GX * GY], pha[GX * GY], phb[GX * GY];
static unsigned frame_bg;

static unsigned hmix(unsigned h, unsigned v) { h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2); return h * 2654435761u; }
static unsigned hflt(unsigned h, float f) { return hmix(h, (unsigned)(int)(f * 32.0f)); }
static void cells_hash(int gx0, int gx1, int gy0, int gy1, unsigned ha, unsigned hb) {
    int x, y;
    for (y = gy0; y <= gy1; y++) for (x = gx0; x <= gx1; x++) {
        int c = y * GX + x;
        cha[c] = hmix(cha[c], ha); chb[c] = hmix(chb[c] ^ 0x5bd1e995u, hb);
    }
}
static void cells_of(float x0, float y0, float x1, float y1, int *gx0, int *gx1, int *gy0, int *gy1) {
    *gx0 = (int)floor(x0 * GX / W); *gx1 = (int)floor(x1 * GX / W); *gy0 = (int)floor(y0 * GY / H); *gy1 = (int)floor(y1 * GY / H);
    if (*gx0 < 0) *gx0 = 0;
    if (*gy0 < 0) *gy0 = 0;
    if (*gx1 > GX - 1) *gx1 = GX - 1;
    if (*gy1 > GY - 1) *gy1 = GY - 1;
}
static void batch_seal(void) {
    op *o;
    int b, k;
    if (!nbat) return;
    if (nops == opcap) { opcap = opcap ? opcap * 2 : 16; ops = (op *)realloc(ops, (size_t)opcap * sizeof *ops); }
    o = &ops[nops++];
    memset(o, 0, sizeof *o);
    o->kind = 0;
    o->b = (batch *)malloc((size_t)nbat * sizeof(batch));
    memcpy(o->b, bat, (size_t)nbat * sizeof(batch));
    o->nb = nbat;
    for (b = 0; b < nbat; b++) {
        for (k = 0; k < GWORDS; k++) o->grid[k] |= bat[b].grid[k];
        bat[b].v = 0; bat[b].cap = 0; bat[b].sh = 0; bat[b].shcap = 0; bat[b].nsh = 0; bat[b].nv = 0;
    }
    nbat = 0;
}
/* queues n vertices (x, y, u, v each, device pixels) as triangles, in color c with alpha a; kind: 0 text, 1 other */
static void bq(GLuint tex, const float *v, int n, unsigned c, float a, int kind, double px) {
    float bx0, by0, bx1, by1, col[4];
    unsigned g[GWORDS], ha, hb;
    int i, b, k, cr[4], cl = 0, gx0, gx1, gy0, gy1, x, y;
    batch *t = 0;
    shp *sp;
    if (n <= 0) return;
    if (clipped) {
        cl = 1;
        cr[0] = (int)floor(clipr[0] * S); cr[1] = (int)floor(clipr[1] * S); cr[2] = (int)ceil(clipr[2] * S); cr[3] = (int)ceil(clipr[3] * S);
        if (cr[2] < 0) cr[2] = 0;
        if (cr[3] < 0) cr[3] = 0;
    }
    bx0 = bx1 = v[0]; by0 = by1 = v[1];
    for (i = 1; i < n; i++) {
        if (v[i * 4] < bx0) bx0 = v[i * 4];
        if (v[i * 4] > bx1) bx1 = v[i * 4];
        if (v[i * 4 + 1] < by0) by0 = v[i * 4 + 1];
        if (v[i * 4 + 1] > by1) by1 = v[i * 4 + 1];
    }
    {
        /* what a clip hides is not covered */
        float cx0 = bx0, cy0 = by0, cx1 = bx1, cy1 = by1;
        if (cl) {
            if (cx0 < cr[0]) cx0 = (float)cr[0];
            if (cy0 < cr[1]) cy0 = (float)cr[1];
            if (cx1 > cr[0] + cr[2]) cx1 = (float)(cr[0] + cr[2]);
            if (cy1 > cr[1] + cr[3]) cy1 = (float)(cr[1] + cr[3]);
            if (cx1 < cx0 || cy1 < cy0) return;
        }
        cells_of(cx0, cy0, cx1, cy1, &gx0, &gx1, &gy0, &gy1);
        {
            /* the pixels counted are those inside the screen and the clip */
            double whole = (double)(bx1 - bx0) * (by1 - by0), ix0 = cx0 < 0 ? 0 : cx0, iy0 = cy0 < 0 ? 0 : cy0, ix1 = cx1 > W ? W : cx1, iy1 = cy1 > H ? H : cy1;
            if (whole > 0) px = ix1 > ix0 && iy1 > iy0 ? px * ((ix1 - ix0) * (iy1 - iy0)) / whole : 0;
        }
    }
    ha = hmix(tex, (unsigned)n); hb = hmix(0x1234567u, (unsigned)kind);
    for (i = 0; i < n; i++) { ha = hflt(ha, v[i * 4]); ha = hflt(ha, v[i * 4 + 1]); hb = hflt(hb, v[i * 4 + 2]); hb = hflt(hb, v[i * 4 + 3]); }
    ha = hmix(ha, c); hb = hmix(hb, (unsigned)(int)(a * 255)); 
    if (cl) { for (k = 0; k < 4; k++) { ha = hmix(ha, (unsigned)cr[k]); } }
    cells_hash(gx0, gx1, gy0, gy1, ha, hb);
    memset(g, 0, sizeof g);
    for (y = gy0; y <= gy1; y++) for (x = gx0; x <= gx1; x++) g[(y * GX + x) / 32] |= 1u << ((y * GX + x) % 32);
    for (b = nbat - 1; b >= 0; b--) {
        if (bat[b].tex == tex && bat[b].clipped == cl && (!cl || !memcmp(bat[b].cr, cr, sizeof cr))) { t = &bat[b]; break; }
        for (k = 0; k < GWORDS; k++) if (bat[b].grid[k] & g[k]) break;
        if (k < GWORDS) break;
    }
    if (!t) {
        if (nbat == NBAT) batch_seal();
        t = &bat[nbat++];
        t->tex = tex; t->clipped = cl; t->nv = 0; t->px = 0; t->kind = kind; t->nsh = 0;
        if (cl) memcpy(t->cr, cr, sizeof cr);
        memset(t->grid, 0, sizeof t->grid);
    }
    for (k = 0; k < GWORDS; k++) t->grid[k] |= g[k];
    if (t->nv + n > t->cap) {
        t->cap = (t->nv + n) * 2;
        t->v = (float *)realloc(t->v, (size_t)t->cap * 8 * sizeof *t->v);
    }
    if (t->nsh == t->shcap) { t->shcap = t->shcap ? t->shcap * 2 : 32; t->sh = (shp *)realloc(t->sh, (size_t)t->shcap * sizeof *t->sh); }
    sp = &t->sh[t->nsh++];
    sp->off = t->nv; sp->n = n; sp->bb[0] = bx0; sp->bb[1] = by0; sp->bb[2] = bx1; sp->bb[3] = by1;
    col[0] = ((c >> 16) & 255) / 255.0f; col[1] = ((c >> 8) & 255) / 255.0f; col[2] = (c & 255) / 255.0f; col[3] = a;
    for (i = 0; i < n; i++) {
        float *o = t->v + (size_t)(t->nv + i) * 8;
        o[0] = v[i * 4]; o[1] = v[i * 4 + 1]; o[2] = v[i * 4 + 2]; o[3] = v[i * 4 + 3];
        o[4] = col[0]; o[5] = col[1]; o[6] = col[2]; o[7] = col[3];
    }
    t->nv += n;
    t->px += px;
}

static float poly[2 * 200], ring[2 * 400];
static int segs_of(float r) {
    int seg = r > 0 ? (int)(r / 1.5f) : 0;
    int cap = detail == GX_HIGH ? 6 : 5;
    if (seg > cap) seg = cap;
    if (r > 0 && seg < 3) seg = 3;
    return seg;
}
/* a rounded rectangle's outline into out, seg points for each corner's quarter (0: a sharp corner) */
static int outline_into(float *out, float x, float y, float w, float h, float r, int seg) {
    int n = 0, c, i;
    static const float C[4][3] = {{1, 0, -1}, {1, 1, 0}, {0, 1, 1}, {0, 0, 2}};
    for (c = 0; c < 4; c++) {
        float cx = C[c][0] ? x + w - r : x + r, cy = C[c][1] ? y + h - r : y + r;
        if (!seg) { out[n++] = cx; out[n++] = cy; continue; }
        for (i = 0; i <= seg; i++) {
            float t = C[c][2] * PI / 2 + (float)i / seg * PI / 2;
            out[n++] = cx + (float)cos(t) * r; out[n++] = cy + (float)sin(t) * r;
        }
    }
    return n / 2;
}
static int outline(float x, float y, float w, float h, float r) { return outline_into(poly, x, y, w, h, r, segs_of(r)); }
static float tri[3 * 200 * 4];
static void fan(int n, unsigned c, float a) {
    int i, k = 0;
    float x0 = poly[0], x1 = poly[0], y0 = poly[1], y1 = poly[1];
    for (i = 1; i + 1 < n; i++) {
        tri[k++] = poly[0]; tri[k++] = poly[1]; tri[k++] = 0; tri[k++] = 0;
        tri[k++] = poly[i * 2]; tri[k++] = poly[i * 2 + 1]; tri[k++] = 0; tri[k++] = 0;
        tri[k++] = poly[i * 2 + 2]; tri[k++] = poly[i * 2 + 3]; tri[k++] = 0; tri[k++] = 0;
    }
    for (i = 1; i < n; i++) {
        if (poly[i * 2] < x0) x0 = poly[i * 2];
        if (poly[i * 2] > x1) x1 = poly[i * 2];
        if (poly[i * 2 + 1] < y0) y0 = poly[i * 2 + 1];
        if (poly[i * 2 + 1] > y1) y1 = poly[i * 2 + 1];
    }
    bq(0, tri, k / 4, c, a, 1, (double)(x1 - x0) * (y1 - y0) * 0.95);
}
/* the band between a rounded rectangle and the one L inside it, as a strip */
static void band(float X, float Y, float Wd, float Hd, float r, float L, unsigned c, float a) {
    float inner[2 * 200], ri = r - L > 0 ? r - L : 0;
    int seg = segs_of(r), n, i, k = 0;
    n = outline_into(poly, X, Y, Wd, Hd, r, seg);
    outline_into(inner, X + L, Y + L, Wd - 2 * L, Hd - 2 * L, ri, seg);
    for (i = 0; i <= n; i++) {
        int j = i % n;
        ring[i * 4] = poly[j * 2]; ring[i * 4 + 1] = poly[j * 2 + 1];
        ring[i * 4 + 2] = inner[j * 2]; ring[i * 4 + 3] = inner[j * 2 + 1];
    }
    /* the strip's points go in order, 0 outer, 1 inner, 2 outer, ...; each three in a row make a triangle */
    for (i = 0; i < 2 * n; i++) {
        int q;
        for (q = 0; q < 3; q++) { tri[k++] = ring[(i + q) * 2]; tri[k++] = ring[(i + q) * 2 + 1]; tri[k++] = 0; tri[k++] = 0; }
    }
    bq(0, tri, k / 4, c, a, 1, (double)(Wd + Hd) * 2 * L);
}
void gx_rect(float x, float y, float w, float h, const gx_box *b) {
    float X = x * S, Y = y * S, Wd = w * S, Hd = h * S, r = b->radius * S, L = b->line * S, a = b->alpha ? b->alpha : 1;
    if (w <= 0 || h <= 0) return;
    if (r > Wd / 2) r = Wd / 2;
    if (r > Hd / 2) r = Hd / 2;
    if (L > 0) {
        if (b->fill != GX_NOFILL) fan(outline(X + L, Y + L, Wd - 2 * L, Hd - 2 * L, r - L > 0 ? r - L : 0), b->color, a);
        band(X, Y, Wd, Hd, r, L, b->edge, b->edge_alpha ? b->edge_alpha : a);
        return;
    }
    fan(outline(X, Y, Wd, Hd, r), b->color, a);
}
void gx_fill(float x, float y, float w, float h, unsigned c, float alpha, float radius) {
    gx_box b;
    memset(&b, 0, sizeof b);
    b.color = c; b.alpha = alpha; b.radius = radius;
    gx_rect(x, y, w, h, &b);
}
void gx_clip(float x, float y, float w, float h) {
    int X = 0, Y = 0, Wd = 0, Hd = 0;
    clipr[0] = x; clipr[1] = y; clipr[2] = w; clipr[3] = h; clipped = 1;
    (void)X; (void)Y; (void)Wd; (void)Hd;
}
void gx_unclip(void) { clipped = 0; }



/* ---- text: glyph quads ----------------------------------------------------------------------------------------------- */
static float run[6 * 5 * 128];
/* draws s (n characters) with atlas a, model placing its left middle at the origin */
static void glyph_run(const tx_atlas *a, const char *s, int n, unsigned c, float alpha) {
    int i, k = 0;
    double qpx = 0;
    float pen = 0, half = a->cell_h / 2.0f;
    while (n > 0) {
        int m = n > 128 ? 128 : n;
        k = 0; qpx = 0;
        for (i = 0; i < m; i++) {
            const tx_glyph *g = tx_glyph_of(a, (unsigned char)s[i]);
            float x0 = pen - 2, x1 = x0 + g->cw, u0 = (float)g->x / a->w, u1 = (float)(g->x + g->cw) / a->w;
            float v0 = (float)g->y / a->h, v1 = (float)(g->y + a->cell_h) / a->h;
            if (s[i] != ' ') {
                float q[6][4];
                int j;
                q[0][0] = x0; q[0][1] = -half; q[0][2] = u0; q[0][3] = v0;
                q[1][0] = x1; q[1][1] = -half; q[1][2] = u1; q[1][3] = v0;
                q[2][0] = x0; q[2][1] = half; q[2][2] = u0; q[2][3] = v1;
                q[3][0] = x1; q[3][1] = -half; q[3][2] = u1; q[3][3] = v0;
                q[4][0] = x1; q[4][1] = half; q[4][2] = u1; q[4][3] = v1;
                q[5][0] = x0; q[5][1] = half; q[5][2] = u0; q[5][3] = v1;
                qpx += (double)g->cw * a->cell_h * run_k * run_k;
                for (j = 0; j < 6; j++) { run[k++] = q[j][0]; run[k++] = q[j][1]; run[k++] = 0; run[k++] = q[j][2]; run[k++] = q[j][3]; }
            }
            pen += g->adv;
        }
        if (k) {
            glEnableClientState(GL_VERTEX_ARRAY); glVertexPointer(3, GL_FLOAT, 20, run);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY); glTexCoordPointer(2, GL_FLOAT, 20, run + 3);
            glDisableClientState(GL_NORMAL_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
            color(c, alpha); use_tex(a->tex, 0, 0);
            glDisable(GL_LIGHTING);
            glDrawArrays(GL_TRIANGLES, 0, k / 5);
            count(1, k / 5, k / 15, qpx);
            count_kind(0, 1);
        }
        /* the next part goes on where this one ended */
        glTranslatef(pen, 0, 0);
        pen = 0;
        s += m; n -= m;
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
}
float gx_measure_n(const char *s, int n, float size, int weight) {
    return tx_measure(s, n, size * S, weight) / S;
}
float gx_measure(const char *s, float size, int weight) { return gx_measure_n(s, (int)strlen(s), size, weight); }
static float gq[6 * 4 * 128];
/* queues s's glyphs, the left middle of the first at (L, T) device pixels, k device pixels to an atlas pixel */
/* the lowest detail draws a string as one rectangle from a sheet; a long one in parts of at most 480 pixels */
static void glyph_queue_low(const tx_atlas *a, const char *s, int n, unsigned c, float alpha, float L, float T, float k) {
    float pen = 0, half = a->cell_h / 2.0f;
    {
        /* a string that lies wholly outside the screen or the clip is not made (a long list is mostly below its window) */
        float x0 = L - 2 * k, x1 = L + tx_width(a, s, n) * k + 2 * k, y0 = T - half * k, y1 = T + half * k, bx0 = 0, by0 = 0, bx1 = (float)W, by1 = (float)H;
        if (clipped) { bx0 = (float)floor(clipr[0] * S); by0 = (float)floor(clipr[1] * S); bx1 = (float)ceil((clipr[0] + clipr[2]) * S); by1 = (float)ceil((clipr[1] + clipr[3]) * S); }
        if (x1 < bx0 || x0 > bx1 || y1 < by0 || y0 > by1) return;
    }
    while (n > 0) {
        int cnt = 1;
        const tex *st;
        while (cnt < n && tx_width(a, s, cnt + 1) <= 480) cnt++;
        st = str_tex(a, s, cnt);
        if (st) {
            float ws = st->su * SHEET, v[6 * 4], x0 = L + (pen - 2) * k, x1 = x0 + ws * k, y0 = T + (st->yo - half) * k, y1 = y0 + st->h * k;
            float u0 = st->ou, u1 = st->ou + st->su, v0 = st->ov, v1 = st->ov + st->sv;
            v[0] = x0; v[1] = y0; v[2] = u0; v[3] = v0;
            v[4] = x1; v[5] = y0; v[6] = u1; v[7] = v0;
            v[8] = x0; v[9] = y1; v[10] = u0; v[11] = v1;
            v[12] = x1; v[13] = y0; v[14] = u1; v[15] = v0;
            v[16] = x1; v[17] = y1; v[18] = u1; v[19] = v1;
            v[20] = x0; v[21] = y1; v[22] = u0; v[23] = v1;
            bq(st->id, v, 6, c, alpha, 0, (double)(x1 - x0) * (y1 - y0));
        }
        pen += tx_width(a, s, cnt);
        s += cnt; n -= cnt;
    }
}
static void glyph_queue(const tx_atlas *a, const char *s, int n, unsigned c, float alpha, float L, float T, float k) {
    int i, m = 0;
    double qpx = 0;
    float pen = 0, half = a->cell_h / 2.0f;
    if (detail == GX_LOW) { glyph_queue_low(a, s, n, c, alpha, L, T, k); return; }
    for (i = 0; i < n; i++) {
        const tx_glyph *g = tx_glyph_of(a, (unsigned char)s[i]);
        if (s[i] != ' ') {
            float x0 = L + (pen - 2) * k, x1 = x0 + g->cw * k, y0 = T - half * k, y1 = T + half * k;
            float u0 = (float)g->x / a->w, u1 = (float)(g->x + g->cw) / a->w;
            float v0 = (float)g->y / a->h, v1 = (float)(g->y + a->cell_h) / a->h;
            float *q = gq + m * 4;
            q[0] = x0; q[1] = y0; q[2] = u0; q[3] = v0;
            q[4] = x1; q[5] = y0; q[6] = u1; q[7] = v0;
            q[8] = x0; q[9] = y1; q[10] = u0; q[11] = v1;
            q[12] = x1; q[13] = y0; q[14] = u1; q[15] = v0;
            q[16] = x1; q[17] = y1; q[18] = u1; q[19] = v1;
            q[20] = x0; q[21] = y1; q[22] = u0; q[23] = v1;
            m += 6;
            qpx += (double)g->cw * a->cell_h * k * k;
            if (m == 6 * 128) { bq(a->tex, gq, m, c, alpha, 0, qpx); m = 0; qpx = 0; }
        }
        pen += g->adv;
    }
    if (m) bq(a->tex, gq, m, c, alpha, 0, qpx);
}
float gx_text(const char *s, float x, float y, float size, int weight, unsigned c, float alpha, int align) {
    const tx_atlas *a;
    float k, w, left;
    int n = (int)strlen(s);
    if (!n) return 0;
    a = tx_atlas_for(size * S, weight);
    if (!a) return 0;
    k = size * S / a->px;
    w = tx_width(a, s, n) * k;
    left = align == GX_CENTER ? x * S - w / 2 : align == GX_RIGHT ? x * S - w : x * S;
    glyph_queue(a, s, n, c, alpha ? alpha : 1, (float)floor(left + 0.5f), (float)floor(y * S + 0.5f), k);
    return w / S;
}

/* ---- the background's soft light ------------------------------------------------------------------------------- */
static void paint_glow(pn_image *im, void *ctx) {
    float c = im->w / 2.0f;
    pn_paint g = pn_radial(c, c, 0, c, 0xffffff, 1, 0xffffff, 0);
    (void)ctx;
    pn_paint_stop(&g, 0.5f, 0xffffff, 0.45f);
    pn_fill_rect(im, 0, 0, (float)im->w, (float)im->h, &g);
}
static void flat_quad(const tex *t, float x0, float y0, float x1, float y1, unsigned c, float alpha);
void gx_glow(float w, float h) {
    tex *t;
    if (detail == GX_LOW) return;           /* the lowest detail has a flat background: two screens of blending are too much for it */
    t = texture("#glow", 254, 254, paint_glow, 0);
    if (!t) return;
    flat_quad(t, (w * 0.7f - 720) * S, (h * -0.1f - 420) * S, (w * 0.7f + 720) * S, (h * -0.1f + 420) * S, 0x23303a, 1);
    flat_quad(t, (w * -0.1f - 540) * S, (h * 1.1f - 360) * S, (w * -0.1f + 540) * S, (h * 1.1f + 360) * S, 0x2a2418, 1);
}

/* ---- icons, painted once for each size ------------------------------------------------------------------------------ */
typedef struct { int icon; } icon_ctx;
static void paint_icon(pn_image *im, void *ctx) {
    int icon = ((icon_ctx *)ctx)->icon;
    float s = im->w / 24.0f;     /* the picture is drawn on a grid of 24 */
    pn_paint white = pn_solid(0xffffff, 1);
    pn_path p;
    pn_path_begin(&p);
#define L(x0, y0, x1, y1, w) pn_path_line(&p, (x0) * s, (y0) * s, (x1) * s, (y1) * s, (w) * s)
    switch (icon) {
    case GX_I_CHAT:             /* a speech bubble with three dots */
        pn_path_round(&p, 2.5f * s, 4 * s, 19 * s, 12.5f * s, 3 * s);
        pn_path_point(&p, 6 * s, 15 * s); pn_path_point(&p, 11 * s, 15 * s); pn_path_point(&p, 5.5f * s, 20.5f * s); pn_path_close(&p);
        pn_fill(im, &p, &white);
        pn_path_begin(&p);
        { pn_paint clear = pn_solid(0x000000, 1); int i; for (i = 0; i < 3; i++) pn_path_ellipse(&p, (7.5f + i * 4.5f) * s, 10.25f * s, 1.4f * s, 1.4f * s, 0);
          /* the dots are cut out by drawing them transparent: clear their pixels */
          (void)clear; }
        {
            pn_image dots; int i;
            pn_image_new(&dots, im->w, im->h);
            pn_fill(&dots, &p, &white);
            for (i = 0; i < im->w * im->h; i++) { int a = im->px[i * 4 + 3] - dots.px[i * 4 + 3]; im->px[i * 4 + 3] = (unsigned char)(a < 0 ? 0 : a); }
            pn_image_free(&dots);
        }
        return;
    case GX_I_FULL:             /* four corners, out */
        L(3, 3.5f, 9, 3.5f, 2.2f); L(3.5f, 3, 3.5f, 9, 2.2f); L(15, 3.5f, 21, 3.5f, 2.2f); L(20.5f, 3, 20.5f, 9, 2.2f);
        L(3, 20.5f, 9, 20.5f, 2.2f); L(3.5f, 15, 3.5f, 21, 2.2f); L(15, 20.5f, 21, 20.5f, 2.2f); L(20.5f, 15, 20.5f, 21, 2.2f);
        break;
    case GX_I_UNFULL:           /* four corners, in */
        L(3, 8.5f, 9, 8.5f, 2.2f); L(8.5f, 3, 8.5f, 9, 2.2f); L(15, 8.5f, 21, 8.5f, 2.2f); L(15.5f, 3, 15.5f, 9, 2.2f);
        L(3, 15.5f, 9, 15.5f, 2.2f); L(8.5f, 15, 8.5f, 21, 2.2f); L(15, 15.5f, 21, 15.5f, 2.2f); L(15.5f, 15, 15.5f, 21, 2.2f);
        break;
    case GX_I_GEAR: {           /* a wheel with eight teeth */
        int i;
        for (i = 0; i < 8; i++) {
            float a = i * PI / 4, c = (float)cos(a), sn = (float)sin(a);
            L(12 + c * 6, 12 + sn * 6, 12 + c * 10.5f, 12 + sn * 10.5f, 3.6f);
        }
        pn_fill(im, &p, &white);
        pn_path_begin(&p); pn_path_ring(&p, 12 * s, 12 * s, 5.5f * s, 4 * s);
        break;
    }
    case GX_I_CLOSE: L(5, 5, 19, 19, 2.4f); L(19, 5, 5, 19, 2.4f); break;
    case GX_I_BACK: L(15, 4, 7, 12, 2.4f); L(7, 12, 15, 20, 2.4f); pn_path_ellipse(&p, 7 * s, 12 * s, 1.2f * s, 1.2f * s, 0); break;
    case GX_I_PULSE: L(2.5f, 12.5f, 6.5f, 12.5f, 2.2f); L(6.5f, 12.5f, 9.5f, 5, 2.2f); L(9.5f, 5, 14.5f, 19, 2.2f);
        L(14.5f, 19, 17.5f, 12.5f, 2.2f); L(17.5f, 12.5f, 21.5f, 12.5f, 2.2f); break;
    case GX_I_MOTD: pn_path_round(&p, 3 * s, 4 * s, 18 * s, 13 * s, 1.5f * s);
        pn_path_point(&p, 6 * s, 16 * s); pn_path_point(&p, 10 * s, 16 * s); pn_path_point(&p, 5 * s, 20.5f * s); pn_path_close(&p); break;
    case GX_I_CHECK: L(4.5f, 12.5f, 9.5f, 17.5f, 2.6f); L(9, 17.5f, 19.5f, 6.5f, 2.6f); break;
    case GX_I_PLAY: pn_path_point(&p, 7 * s, 4 * s); pn_path_point(&p, 19 * s, 12 * s); pn_path_point(&p, 7 * s, 20 * s); pn_path_close(&p); break;
    case GX_I_BRAND: {          /* Play's own mark, in its colors: a green board with two light and two dark discs */
        pn_paint c1 = pn_solid(0x1f5c46, 1), c2 = pn_solid(0x277255, 1), lt = pn_solid(0xf4efe4, 1), dk = pn_solid(0x191c20, 1);
        float k = im->w / 32.0f;
        pn_path_round(&p, 0, 0, 32 * k, 32 * k, 7 * k); pn_fill(im, &p, &c1);
        pn_path_begin(&p); pn_path_round(&p, 3 * k, 3 * k, 26 * k, 26 * k, 4 * k); pn_fill(im, &p, &c2);
        pn_fill_circle(im, 11 * k, 11 * k, 5 * k, &lt); pn_fill_circle(im, 21 * k, 21 * k, 5 * k, &lt);
        pn_fill_circle(im, 21 * k, 11 * k, 5 * k, &dk); pn_fill_circle(im, 11 * k, 21 * k, 5 * k, &dk);
        return;
    }
    case GX_I_MENU: {           /* three dots in a row */
        int i;
        for (i = 0; i < 3; i++) pn_path_ellipse(&p, (5 + i * 7) * s, 12 * s, 2.1f * s, 2.1f * s, 0);
        break;
    }
    case GX_I_PLUS: L(12, 4.5f, 12, 19.5f, 2.4f); pn_fill(im, &p, &white); pn_path_begin(&p); L(4.5f, 12, 19.5f, 12, 2.4f); break;
    case GX_I_MINUS: L(4.5f, 12, 19.5f, 12, 2.4f); break;
    case GX_I_FIT: L(3, 3.5f, 8, 3.5f, 2); L(3.5f, 3, 3.5f, 8, 2); L(16, 3.5f, 21, 3.5f, 2); L(20.5f, 3, 20.5f, 8, 2);
        L(3, 20.5f, 8, 20.5f, 2); L(3.5f, 16, 3.5f, 21, 2); L(16, 20.5f, 21, 20.5f, 2); L(20.5f, 16, 20.5f, 21, 2);
        pn_fill(im, &p, &white); pn_path_begin(&p); pn_path_round(&p, 8 * s, 8 * s, 8 * s, 8 * s, 1.5f * s); break;
    case GX_I_LOBBY: L(3.5f, 11, 12, 3.5f, 2.2f); L(12, 3.5f, 20.5f, 11, 2.2f); pn_fill(im, &p, &white); pn_path_begin(&p);
        pn_path_rect(&p, 6 * s, 10.5f * s, 2.2f * s, 9.5f * s); pn_fill(im, &p, &white); pn_path_begin(&p);
        pn_path_rect(&p, 15.8f * s, 10.5f * s, 2.2f * s, 9.5f * s); pn_fill(im, &p, &white); pn_path_begin(&p);
        pn_path_rect(&p, 6 * s, 18 * s, 12 * s, 2.2f * s); break;
    default: break;
    }
#undef L
    pn_fill(im, &p, &white);
}
void gx_icon(int icon, float x, float y, float size, unsigned c, float alpha) {
    char key[32];
    int px = pot((int)(size * S + 0.5f) + 2) - 2;
    icon_ctx ic;
    tex *t;
    float X0 = (float)floor(x * S + 0.5f), Y0 = (float)floor(y * S + 0.5f), Sz = (float)floor(size * S + 0.5f);
    ic.icon = icon;
    key[0] = 'i'; key[1] = (char)('A' + icon); key[2] = 0;
    {
        int n = px, k = 2; char d[8]; int m = 0;
        while (n) { d[m++] = (char)('0' + n % 10); n /= 10; }
        while (m) key[k++] = d[--m];
        key[k] = 0;
    }
    t = texture(key, px, px, paint_icon, &ic);
    if (!t) return;
    flat_quad(t, X0, Y0, X0 + Sz, Y0 + Sz, c, alpha);
}
static void flat_quad(const tex *t, float X0, float Y0, float X1, float Y1, unsigned c, float alpha) {
    float v[6 * 4], u0 = t->ou, u1 = t->ou + t->su, v0 = t->ov, v1 = t->ov + t->sv;
    v[0] = X0; v[1] = Y0; v[2] = u0; v[3] = v0;
    v[4] = X1; v[5] = Y0; v[6] = u1; v[7] = v0;
    v[8] = X1; v[9] = Y1; v[10] = u1; v[11] = v1;
    v[12] = X0; v[13] = Y0; v[14] = u0; v[15] = v0;
    v[16] = X1; v[17] = Y1; v[18] = u1; v[19] = v1;
    v[20] = X0; v[21] = Y1; v[22] = u0; v[23] = v1;
    bq(t->id, v, 6, c, alpha ? alpha : 1, 1, (double)(X1 - X0) * (Y1 - Y0));
}

/* ---- the scene ---------------------------------------------------------------------------------------------------- */
static void cam_fit(const gx_view *v, int cw, int ch) {
    float tilt = v->tilt * PI / 180, asp = (float)cw / ch, pad = v->win ? 0 : (v->pad ? v->pad : 0.4f);
    float zt = v->win ? 0 : (v->z ? v->z : 0.6f), lim = v->win ? 1 : 0.985f;
    float x0 = v->win ? v->wx : 0, y0 = v->win ? v->wy : 0, x1 = v->win ? v->wx + v->ww : v->w, y1 = v->win ? v->wy + v->wh : v->h;
    float cx = (x0 + x1) / 2, cy = -(y0 + y1) / 2, lo = 1, hi = 300, pts[8][3], eye[3], ctr[3], pr[16], vw[16], t[16];
    int it, i;
    for (i = 0; i < 4; i++) {
        float px = (i & 1) ? x1 + pad : x0 - pad, py = (i & 2) ? y1 + pad : y0 - pad;
        pts[i * 2][0] = px; pts[i * 2][1] = -py; pts[i * 2][2] = 0;
        pts[i * 2 + 1][0] = px; pts[i * 2 + 1][1] = -py; pts[i * 2 + 1][2] = zt;
    }
    persp(pr, FOV, asp, 0.5f, 400);
    ctr[0] = cx; ctr[1] = cy; ctr[2] = 0;
    for (it = 0; it < 30; it++) {
        float d = (lo + hi) / 2, q[3];
        int ok = 1;
        eye[0] = cx; eye[1] = cy - d * (float)sin(tilt); eye[2] = d * (float)cos(tilt);
        look_at(vw, eye, ctr); mul(pr, vw, t);
        for (i = 0; i < 8 && ok; i++) { xform(t, pts[i], q); if (fabs(q[0]) > lim || fabs(q[1]) > lim) ok = 0; }
        if (ok) hi = d; else lo = d;
    }
    eye[0] = cx; eye[1] = cy - hi * (float)sin(tilt); eye[2] = hi * (float)cos(tilt);
    look_at(viewm, eye, ctr);
    near_ = hi * 0.3f < 0.5f ? 0.5f : hi * 0.3f; far_ = hi * 3; asp_ = asp;
    persp(projm, FOV, asp, near_, far_);
    mul(projm, viewm, vp);
    invert(vp, inv);
}
void gx_unproject(float px, float py, float z, float *bx, float *by) {
    float nx = (px * S - sr[0]) / sr[2] * 2 - 1, ny = 1 - (py * S - sr[1]) / sr[3] * 2, a[3], b[3], p[3], t;
    p[0] = nx; p[1] = ny; p[2] = -1; xform(inv, p, a);
    p[2] = 1; xform(inv, p, b);
    t = (z - a[2]) / (b[2] - a[2]);
    *bx = a[0] + (b[0] - a[0]) * t;
    *by = -(a[1] + (b[1] - a[1]) * t);
}
void gx_project(float bx, float by, float z, float *px, float *py) {
    float p[3], q[3];
    p[0] = bx; p[1] = -by; p[2] = z;
    xform(vp, p, q);
    *px = ((q[0] + 1) / 2 * sr[2] + sr[0]) / S;
    *py = ((1 - q[1]) / 2 * sr[3] + sr[1]) / S;
}
void gx_outline(const gx_view *v, float x, float y, float w, float h, float z, float *out) {
    float sv[16], sp[16], sw[16], si[16], sn = near_, sf = far_, sa = asp_;
    int sx[4], i, Wd = (int)(w * S + 0.5f), Hd = (int)(h * S + 0.5f);
    static const int cx[4] = {0, 1, 1, 0}, cy[4] = {0, 0, 1, 1};
    memcpy(sv, viewm, sizeof sv); memcpy(sp, projm, sizeof sp); memcpy(sw, vp, sizeof sw); memcpy(si, inv, sizeof si);
    memcpy(sx, sr, sizeof sx);
    sr[0] = (int)(x * S + 0.5f); sr[1] = (int)(y * S + 0.5f); sr[2] = Wd < 1 ? 1 : Wd; sr[3] = Hd < 1 ? 1 : Hd;
    cam_fit(v, sr[2], sr[3]);
    for (i = 0; i < 4; i++) gx_project(cx[i] ? v->w : 0, cy[i] ? v->h : 0, z, out + 2 * i, out + 2 * i + 1);
    memcpy(viewm, sv, sizeof sv); memcpy(projm, sp, sizeof sp); memcpy(vp, sw, sizeof sw); memcpy(inv, si, sizeof si);
    memcpy(sr, sx, sizeof sx);
    near_ = sn; far_ = sf; asp_ = sa;
}
static float ppu_of(const gx_view *v) {
    float a, ay, b, by, d;
    gx_project(v->w / 2, v->h / 2, 0, &a, &ay);
    gx_project(v->w / 2 + 1, v->h / 2, 0, &b, &by);
    d = (float)fabs(b - a) * S;
    return d < 8 ? 8 : d;
}

static int draw_lim[4];                 /* the part of the screen being drawn: x, y, w, h from the top left */
static int has_lim;
/* the pixels a mesh fills: the box that its corners cover on the screen, at 55% */
static double mesh_px(const mesh *m, const float *model) {
    float mv[16], c8[3], bx0 = 1e9f, bx1 = -1e9f, by0 = 1e9f, by1 = -1e9f;
    const float *lo = m->lo, *hi = m->hi;
    int i;
    mul(vp, model, mv);
    for (i = 0; i < 8; i++) {
        float p[3];
        p[0] = (i & 1) ? hi[0] : lo[0]; p[1] = (i & 2) ? hi[1] : lo[1]; p[2] = (i & 4) ? hi[2] : lo[2];
        xform(mv, p, c8);
        if (c8[0] < bx0) bx0 = c8[0];
        if (c8[0] > bx1) bx1 = c8[0];
        if (c8[1] < by0) by0 = c8[1];
        if (c8[1] > by1) by1 = c8[1];
    }
    if (bx0 < -1) bx0 = -1;
    if (bx1 > 1) bx1 = 1;
    if (by0 < -1) by0 = -1;
    if (by1 > 1) by1 = 1;
    if (bx1 <= bx0 || by1 <= by0) return 0;
    {
        /* in device pixels, and no more than the part being drawn */
        double x0 = sr[0] + (bx0 + 1) / 2 * sr[2], x1 = sr[0] + (bx1 + 1) / 2 * sr[2], y0 = sr[1] + (1 - by1) / 2 * sr[3], y1 = sr[1] + (1 - by0) / 2 * sr[3];
        if (has_lim) {
            if (x0 < draw_lim[0]) x0 = draw_lim[0];
            if (y0 < draw_lim[1]) y0 = draw_lim[1];
            if (x1 > draw_lim[0] + draw_lim[2]) x1 = draw_lim[0] + draw_lim[2];
            if (y1 > draw_lim[1] + draw_lim[3]) y1 = draw_lim[1] + draw_lim[3];
            if (x1 <= x0 || y1 <= y0) return 0;
        }
        return (x1 - x0) * (y1 - y0) * 0.55;
    }
}

/* The lowest detail draws a mesh with no lighting by the card. Each vertex gets its color from the flat face it belongs
 * to, worked out here from the same two lights, the vertices are put through the model matrix here, only the faces that
 * turn toward the eye are kept, and everything of a scene that comes from the same sheet goes out in one call. Every
 * mesh at this detail has a normal to each face, so the shading is flat, and its flat colors are read from the sheet's
 * white texel, so a mesh with a picture and a mesh without are drawn together. */
static float *lc, *lb;
static int *lseen;
static int lccap, lbcap, lbn;
static GLuint lb_id;
static double lb_px;
static void low_flush(void) {
    if (!lbn) return;
    glMatrixMode(GL_MODELVIEW);
    glEnableClientState(GL_VERTEX_ARRAY); glVertexPointer(3, GL_FLOAT, 36, lb);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY); glTexCoordPointer(2, GL_FLOAT, 36, lb + 3);
    glEnableClientState(GL_COLOR_ARRAY); glColorPointer(4, GL_FLOAT, 36, lb + 5);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisable(GL_LIGHTING);
    use_tex(lb_id, 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, lbn);
    glDisableClientState(GL_COLOR_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    count_kind(2, 1);
    count(1, lbn, lbn / 3, lb_px);
    lbn = 0; lb_px = 0;
}
static void draw_low(const mesh *m, const float *model, unsigned a, unsigned b, int has_b, const tex *t, int tex_where, float alpha, int unlit) {
    float mv[16], s2[3], l0[3], ca[3], cb[3];
    int i, k, whole = tex_where == 2, textured = t && t->sheet && t->gen == sheet_gen;
    GLuint id;
    double px;
    int before;
    /* a picture that went into no sheet because they were full has a texture of its own, and a mesh drawn all over with it is drawn from it */
    if (!textured && whole && t && t->id && !t->sheet) textured = 1;
    id = textured ? t->id : sheets[sheet_first() < 0 ? 0 : sheet_first()].id;
    if (lbn && id != lb_id) low_flush();
    lb_id = id;
    if (m->nv > lccap) { lccap = m->nv * 2; lc = (float *)realloc(lc, (size_t)lccap * 6 * sizeof *lc); lseen = (int *)realloc(lseen, (size_t)lccap * sizeof *lseen); }
    mul(viewm, model, mv);
    for (k = 0; k < 3; k++) { s2[k] = model[k * 4] * model[k * 4] + model[k * 4 + 1] * model[k * 4 + 1] + model[k * 4 + 2] * model[k * 4 + 2]; if (s2[k] < 1e-9f) s2[k] = 1e-9f; }
    l0[0] = -0.45f; l0[1] = 0.55f; l0[2] = 0.9f; norm3(l0);
    rgb(a, ca); rgb(has_b ? b : a, cb);
    /* lc: for each vertex its color (4) and its place in the sheet (2) */
    for (i = 0; i < m->nv; i++) {
        const float *v = m->v + i * 9;
        float n[3], e[3], len, sh = 1, *c = lc + i * 6;
        int tag = v[8] >= 0.5f, pic = textured && (whole || tag);
        const float *base = pic ? (whole ? ca : (const float *)0) : (tag || whole || !has_b ? ca : cb);
        if (!unlit) {
            n[0] = v[3] / s2[0]; n[1] = v[4] / s2[1]; n[2] = v[5] / s2[2];
            e[0] = mv[0] * n[0] + mv[4] * n[1] + mv[8] * n[2]; e[1] = mv[1] * n[0] + mv[5] * n[1] + mv[9] * n[2]; e[2] = mv[2] * n[0] + mv[6] * n[1] + mv[10] * n[2];
            len = (float)sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
            if (len > 1e-9f) { e[0] /= len; e[1] /= len; e[2] /= len; }
            sh = e[0] * l0[0] + e[1] * l0[1] + e[2] * l0[2];
            sh = 0.41f + 0.62f * (sh > 0 ? sh : 0) + 0.11f * (e[2] > 0 ? e[2] : 0);
        }
        for (k = 0; k < 3; k++) { float cv = (base ? base[k] : 1.0f) * sh; c[k] = cv > 1 ? 1 : cv; }
        c[3] = alpha;
        if (pic) { c[4] = t->ou + t->su * v[6]; c[5] = t->ov + t->sv * v[7]; } else { c[4] = white_u; c[5] = white_v; }
    }
    before = lbn;
    /* the faces turned toward the eye: the normal of a face's first vertex, against where that vertex is */
    for (k = 0; k < m->n0 + m->n1; k += 3) {
        const float *v = m->v + m->i[k] * 9;
        float n[3], e[3], p[3];
        int j;
        n[0] = v[3] / s2[0]; n[1] = v[4] / s2[1]; n[2] = v[5] / s2[2];
        e[0] = mv[0] * n[0] + mv[4] * n[1] + mv[8] * n[2]; e[1] = mv[1] * n[0] + mv[5] * n[1] + mv[9] * n[2]; e[2] = mv[2] * n[0] + mv[6] * n[1] + mv[10] * n[2];
        p[0] = mv[0] * v[0] + mv[4] * v[1] + mv[8] * v[2] + mv[12]; p[1] = mv[1] * v[0] + mv[5] * v[1] + mv[9] * v[2] + mv[13]; p[2] = mv[2] * v[0] + mv[6] * v[1] + mv[10] * v[2] + mv[14];
        if (e[0] * p[0] + e[1] * p[1] + e[2] * p[2] >= 0) continue;
        if ((lbn + 3) * 9 > lbcap) { lbcap = (lbn + 3) * 9 * 2 + 900; lb = (float *)realloc(lb, (size_t)lbcap * sizeof *lb); }
        for (j = 0; j < 3; j++) {
            const float *w = m->v + m->i[k + j] * 9, *c = lc + m->i[k + j] * 6;
            float *o = lb + (size_t)lbn * 9;
            o[0] = model[0] * w[0] + model[4] * w[1] + model[8] * w[2] + model[12];
            o[1] = model[1] * w[0] + model[5] * w[1] + model[9] * w[2] + model[13];
            o[2] = model[2] * w[0] + model[6] * w[1] + model[10] * w[2] + model[14];
            o[3] = c[4]; o[4] = c[5]; o[5] = c[0]; o[6] = c[1]; o[7] = c[2]; o[8] = c[3];
            lbn++;
        }
    }
    (void)i; px = lbn > before ? mesh_px(m, model) : 0;
    lb_px += px;
}
/* draws mesh m with model matrix model. tex_where: 1 the texture on the tagged part, in DECAL; 2 on all of it, in
 * MODULATE. b: the untagged part's color, or 0 for a. */
static void draw(const mesh *m, const float *model, unsigned a, unsigned b, int has_b, const tex *t, int tex_where,
                 float spec, float shine, float alpha, int unlit) {
    float sp[4];
    int single = tex_where == 2 || (!has_b && !t), calls = single ? 1 : (m->n0 && m->n1 ? 2 : 1);
    if (detail == GX_LOW) { draw_low(m, model, a, b, has_b, t, tex_where, alpha, unlit); return; }
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glMultMatrixf(model);
    if (unlit) glDisable(GL_LIGHTING);
    else {
        glEnable(GL_LIGHTING);
        sp[0] = sp[1] = sp[2] = spec; sp[3] = 1;
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, sp); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shine);
    }
    glEnableClientState(GL_VERTEX_ARRAY); glVertexPointer(3, GL_FLOAT, 36, m->v);
    if (!unlit) { glEnableClientState(GL_NORMAL_ARRAY); glNormalPointer(GL_FLOAT, 36, m->v + 3); }
    glEnableClientState(GL_TEXTURE_COORD_ARRAY); glTexCoordPointer(2, GL_FLOAT, 36, m->v + 6);
    glDisableClientState(GL_COLOR_ARRAY);
    if (single) {
        color(a, alpha);
        use_tex(tex_where == 2 && t ? t->id : 0, 0, tex_where == 2 ? t : 0);
        glDrawElements(GL_TRIANGLES, m->n0 + m->n1, GL_UNSIGNED_SHORT, m->i);
    } else {
        if (m->n0) { color(has_b ? b : a, alpha); use_tex(0, 0, 0); glDrawElements(GL_TRIANGLES, m->n0, GL_UNSIGNED_SHORT, m->i); }
        if (m->n1) { color(a, alpha); use_tex(t ? t->id : 0, 1, t); glDrawElements(GL_TRIANGLES, m->n1, GL_UNSIGNED_SHORT, m->i + m->n0); }
    }
    count_kind(2, calls);
    count(calls, m->nv, (m->n0 + m->n1) / 3, mesh_px(m, model));
    if (!unlit) count_lit(m->nv);
    glDisableClientState(GL_NORMAL_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glPopMatrix();
}

static void build_meshes(void) {
    quad_mesh(&m_quad);
    if (detail == GX_LOW) { disc_low(&m_disc, 20); rounded_box(&m_die, 0.5f, 0.5f, 0.5f, 0.11f, 2, 1); }
    else { disc_mesh(&m_disc, 20, 3, 0.28f); disc_mesh(&m_disc2, 12, 1, 0.28f); rounded_box(&m_die, 0.5f, 0.5f, 0.5f, 0.11f, 4, 1); }
}

/* standard textures */
static void paint_white(pn_image *im, void *ctx) { (void)ctx; pn_image_clear(im, 1, 1, 1, 1); }
static void paint_shadow(pn_image *im, void *ctx) {
    float c = im->w / 2.0f;
    pn_paint g = pn_radial(c, c, 4, c, 0x000000, 0.55f, 0x000000, 0);
    (void)ctx;
    pn_paint_stop(&g, 0.55f, 0x000000, 0.22f);
    pn_fill_rect(im, 0, 0, (float)im->w, (float)im->h, &g);
}
static void paint_shape(pn_image *im, void *ctx) {
    int shape = *(int *)ctx;
    pn_paint white = pn_solid(0xffffff, 1);
    pn_path p;
    float k = im->w / 256.0f;    /* drawn on a grid of 256 */
    pn_path_begin(&p);
    if (shape == GX_DOT) pn_path_ellipse(&p, 128 * k, 128 * k, 120 * k, 120 * k, 0);
    else if (shape == GX_RING) pn_path_ring(&p, 128 * k, 128 * k, 112 * k, 18 * k);
    else if (shape == GX_FRAME) {
        pn_path_rect(&p, 0, 0, 256 * k, 256 * k);
        pn_path_point(&p, 20 * k, 20 * k); pn_path_point(&p, 20 * k, 236 * k); pn_path_point(&p, 236 * k, 236 * k); pn_path_point(&p, 236 * k, 20 * k);
        pn_path_close(&p);
    } else pn_path_round(&p, 4 * k, 4 * k, 248 * k, 248 * k, 40 * k);
    pn_fill(im, &p, &white);
}
static const float PIPS[7][6][2] = {{{0}}, {{.5f, .5f}}, {{.27f, .27f}, {.73f, .73f}}, {{.25f, .25f}, {.5f, .5f}, {.75f, .75f}},
    {{.27f, .27f}, {.73f, .27f}, {.27f, .73f}, {.73f, .73f}}, {{.25f, .25f}, {.75f, .25f}, {.5f, .5f}, {.25f, .75f}, {.75f, .75f}},
    {{.27f, .23f}, {.73f, .23f}, {.27f, .5f}, {.73f, .5f}, {.27f, .77f}, {.73f, .77f}}};
typedef struct { int kind; unsigned ink, face; } die_ctx;
static void paint_die(pn_image *im, void *ctx) {
    die_ctx *d = (die_ctx *)ctx;
    static const int CUBE[6] = {64, 2, 4, 32, 16, 8};
    int f, k;
    for (f = 0; f < 6; f++) {
        /* the face is 254 square inside its cell's gutter */
        float x = (float)(f % 3) * 256 + 1, y = (float)(f / 3) * 256 + 1, s = 254;
        pn_paint face = pn_solid(d->face, 1), ink = pn_solid(d->ink, 1);
        pn_fill_rect(im, x, y, s, s, &face);
        if (d->kind == 1) {
            char num[4];
            pn_path p;
            int n = CUBE[f], m = 0;
            pn_path_begin(&p); pn_path_rect(&p, x + s * 0.1f, y + s * 0.1f, s * 0.8f, s * 0.8f);
            pn_path_point(&p, x + s * 0.115f, y + s * 0.115f); pn_path_point(&p, x + s * 0.115f, y + s * 0.885f);
            pn_path_point(&p, x + s * 0.885f, y + s * 0.885f); pn_path_point(&p, x + s * 0.885f, y + s * 0.115f); pn_path_close(&p);
            pn_fill(im, &p, &ink);
            if (n >= 10) num[m++] = (char)('0' + n / 10);
            num[m++] = (char)('0' + n % 10); num[m] = 0;
            tx_paint(im, num, x + s / 2, y + s * 0.54f, s * (n > 9 ? 0.42f : 0.55f), 700, d->ink, 1);
        } else {
            pn_paint sh = pn_radial(x + s / 2, y + s / 2, s * 0.1f, s * 0.75f, 0xffffff, 0, 0x000000, 0.1f);
            pn_fill_rect(im, x, y, s, s, &sh);
            for (k = 0; k < f + 1; k++) {
                pn_paint dark = pn_solid(0x000000, 0.25f);
                pn_fill_circle(im, x + PIPS[f + 1][k][0] * s, y + PIPS[f + 1][k][1] * s, s * 0.085f, &ink);
                pn_fill_circle(im, x + PIPS[f + 1][k][0] * s - s * 0.012f, y + PIPS[f + 1][k][1] * s - s * 0.012f, s * 0.06f, &dark);
            }
        }
    }
    for (f = 0; f < 6; f++) pn_image_gutter(im, (f % 3) * 256 + 1, (f / 3) * 256 + 1, 254, 254);
}
typedef struct { const gx_item *it; } item_ctx;
static void paint_mark(pn_image *im, void *ctx) {
    const gx_item *it = ((item_ctx *)ctx)->it;
    /* only the marks: where the picture is clear, DECAL shows the disc's own lit color */
    float k = im->w / 256.0f;
    if (it->kind == 1) {
        pn_paint ring = pn_solid(it->ink, 0.55f), inner = pn_solid(it->ink, 0.35f);
        pn_path p;
        pn_path_begin(&p); pn_path_ring(&p, 128 * k, 128 * k, 78 * k, 7 * k); pn_fill(im, &p, &ring);
        if (!it->text) { pn_path_begin(&p); pn_path_ring(&p, 128 * k, 128 * k, 44 * k, 7 * k); pn_fill(im, &p, &inner); }
    }
    if (it->text) tx_paint(im, it->text, 128 * k, 136 * k, (strlen(it->text) > 1 ? 96 : 120) * k, 700, it->ink2, 1);
}
static void paint_tile_text(pn_image *im, void *ctx) {
    const gx_item *it = ((item_ctx *)ctx)->it;
    float w = (float)im->w, h = (float)im->h;      /* only the letters: DECAL shows the tile's own lit color round them */
    tx_paint(im, it->text, w * (it->sub ? 0.46f : 0.5f), h * 0.54f, w * 0.62f, 700, it->ink, 1);
    if (it->sub) tx_paint_right(im, it->sub, w * 0.9f, h * 0.8f, w * 0.62f * 0.36f, 600, it->ink2 ? it->ink2 : it->ink, 1);
}
static void paint_item(pn_image *im, void *ctx) {
    const gx_item *it = ((item_ctx *)ctx)->it;
    it->paint(im, it->ctx);
}
static void keyfmt(char *out, int size, const char *a, const char *b, int n) {
    int k = 0;
    while (*a && k < size - 12) out[k++] = *a++;
    while (b && *b && k < size - 12) out[k++] = *b++;
    out[k++] = '|';
    { char d[12]; int m = 0; if (n < 0) { out[k++] = '-'; n = -n; } do { d[m++] = (char)('0' + n % 10); n /= 10; } while (n); while (m) out[k++] = d[--m]; }
    out[k] = 0;
}

/* A board's painted top: painted once at the size it is shown, cut into pieces of at most 1022 pixels a side, each a
 * texture with its gutter and drawn over its part of the board. */
static void board_top(const gx_item *it, float ppu) {
    int res = (int)(((it->w > it->h ? it->w : it->h) * ppu) + 0.5f), pw, ph, tx, ty;
    int step = maxtex - 2;
    char key[80], k2[80];
    item_ctx ic;
    pn_image full;
    int painted = 0;
    if (res < 512) res = 512;
    if (res > 4096) res = 4096;
    if (detail == GX_LOW) {
        /* two pieces across, or two and a half with large textures (one on a card with small sheets), each with its gutter 252 across so that it fits a sheet of pictures,
         * whatever the screen's size */
        if (step > SHEET - 2) step = SHEET - 2;
        if (step > SHEET_HC - 6) step = SHEET_HC - 6;
        if (step > 250) step = 250;
        res = LOW_BIG ? step * LOW_EIGHTHS / 2 : step;
    }
    pw = (int)(res * it->w / (it->w > it->h ? it->w : it->h) + 0.5f);
    ph = (int)(res * it->h / (it->w > it->h ? it->w : it->h) + 0.5f);
    keyfmt(key, sizeof key, "B", it->key, pw * 10000 + ph);
    ic.it = it;
    full.px = 0;
    for (ty = 0; ty < ph; ty += step) for (tx = 0; tx < pw; tx += step) {
        int w = pw - tx < step ? pw - tx : step, h = ph - ty < step ? ph - ty : step;
        float model[16], t1[16], t2[16];
        tex *t;
        keyfmt(k2, sizeof k2, key, "@", tx * 10000 + ty);
        t = tex_find(k2);
        if (!t) {
            pn_image part;
            int y;
            if (!painted) { if (pn_image_new(&full, pw, ph)) return; paint_item(&full, &ic); painted = 1; }
            if (pn_image_new(&part, pot(w + 2), pot(h + 2))) continue;
            /* the piece at (1, 1), with its gutter taken from the pixels round it on the board, or its own edge */
            for (y = 0; y < h + 2; y++) {
                int sy = ty - 1 + y < 0 ? 0 : ty - 1 + y >= ph ? ph - 1 : ty - 1 + y, x;
                for (x = 0; x < w + 2; x++) {
                    int sx = tx - 1 + x < 0 ? 0 : tx - 1 + x >= pw ? pw - 1 : tx - 1 + x;
                    memcpy(part.px + (y * part.w + x) * 4, full.px + ((size_t)sy * pw + sx) * 4, 4);
                }
            }
            t = tex_slot(k2);
            if (detail != GX_LOW || !sheet_place(&part, w, h, t)) {
                t->id = upload(&part);
                t->bytes = last_up; t->w = last_w; t->h = last_h;
                t->su = (float)w / part.w; t->sv = (float)h / part.h; t->ou = 1.0f / part.w; t->ov = 1.0f / part.h;
            }
            pn_image_free(&part);
        }
        {
            float x0 = (float)tx / pw * it->w, x1 = (float)(tx + w) / pw * it->w, y0 = (float)ty / ph * it->h, y1 = (float)(ty + h) / ph * it->h;
            translate(t1, (x0 + x1) / 2, -(y0 + y1) / 2, 0.0005f); scalem(t2, x1 - x0, y1 - y0, 1); mul(t1, t2, model);
            draw(&m_quad, model, 0xffffff, 0, 0, t, 2, 0, 1, 1, 0);
        }
    }
    if (painted) pn_image_free(&full);
}

static void scene_item(const gx_item *it, float ppu) {
    float model[16], t1[16], t2[16], t3[16];
    item_ctx ic;
    char key[80];
    tex *t = 0;
    ic.it = it;
    switch (it->t) {
    case GX_BOARD: {
        float d = it->d ? it->d : 0.3f;
        translate(model, it->w / 2, -it->h / 2, -d / 2 - 0.001f);
        draw(box_mesh(it->w / 2, it->h / 2, d / 2, 0.02f), model, it->b ? it->b : 0x333333, 0, 0, 0, 0, 0.08f, 40, 1, 0);
        board_top(it, ppu);
        break;
    }
    case GX_BOX:
        if (it->paint) { keyfmt(key, sizeof key, "X", it->key, 512); t = texture_b(key, 510, 510, paint_item, &ic, 0, (long)it->a); }
        translate(model, it->x, -it->y, it->z + it->d / 2);
        if (it->rot) { axis_angle(t1, 0, 0, 1, it->rot); mul(model, t1, model); }
        draw(box_mesh(it->w / 2, it->h / 2, it->d / 2, it->r), model, it->a, 0, 0, t, t ? 1 : 0, it->spec ? it->spec : 0.15f, 40, 1, 0);
        break;
    case GX_TERRAIN:
        if (strcmp(terrain_key, it->key ? it->key : "")) {
            free_mesh(&m_terrain);
            terrain_mesh(&m_terrain, it->heights, it->nheights, it->d ? it->d : 2, it->band ? it->band : 0.7f, it->bottom ? it->bottom : 1.5f);
            strncpy(terrain_key, it->key ? it->key : "", sizeof terrain_key - 1);
        }
        translate(model, it->x, -it->y, it->z);
        draw(&m_terrain, model, it->a, it->b, 1, 0, 0, 0.05f, 12, 1, 0);
        break;
    case GX_DISC: {
        int top = it->kind == 1 || it->text;
        translate(model, it->x, -it->y, it->z + (it->flip ? it->r * (float)fabs(sin(it->flip)) * 0.9f : 0));
        if (it->flip) {
            translate(t1, 0, 0, it->h / 2); axis_angle(t2, -it->ay, -it->ax, 0, it->flip); mul(t1, t2, t3);
            translate(t1, 0, 0, -it->h / 2); mul(t3, t1, t2); mul(model, t2, model);
        }
        scalem(t1, it->r, it->r, it->h); mul(model, t1, model);
        if (top) {
            char col[32];
            keyfmt(col, sizeof col, "D", it->text, (int)((it->a ^ (it->ink << 3) ^ (it->ink2 << 7)) & 0x7fffffff));
            keyfmt(key, sizeof key, col, it->kind ? "r" : "", (int)it->a);
            t = texture_b(key, 254, 254, paint_mark, &ic, 0, (long)it->a);
        }
        draw(disc_lod && m_disc2.v ? &m_disc2 : &m_disc, model, it->a, it->b, it->b != it->a && it->b, t, t ? 1 : 0, it->spec ? it->spec : 0.45f, 60, 1, 0);
        break;
    }
    case GX_TILE: {
        float hz = (it->d ? it->d : 0.18f) / 2, mx = it->w > it->h ? it->w : it->h;
        int tpx = pot((int)(mx * ppu * 1.2f));
        if (tpx < 32) tpx = 32;
        if (tpx > 512) tpx = 512;
        if (detail == GX_LOW) {
            /* a sheet holds a picture of any size, so the lowest detail takes the first of these steps that is not smaller than the tile is
             * drawn, and no more than 84. Three rows of 84 fill a sheet, so a table of 50 faces stays within a few sheets. */
            static const int ladder[6] = {32, 40, 48, 64, 72, 84};
            int want = (int)(mx * ppu + 0.5f), j;
            for (j = 0; j < 5 && ladder[j] < want; j++) {}
            tpx = ladder[j] * LOW_EIGHTHS / 4;
            if (!LOW_BIG) { tpx = pot((int)(mx * ppu * 0.6f)); if (tpx < 16) tpx = 16; }
        }
        if (it->paint) { keyfmt(key, sizeof key, "P", it->key, tpx); t = texture_b(key, tpx - 2, (int)((tpx - 2) * it->h / it->w + 0.5f), paint_item, &ic, 0, (long)it->a); }
        else if (it->text) {
            char k1[48];
            keyfmt(k1, sizeof k1, it->text, it->sub, (int)(it->ink & 0xffffff));
            keyfmt(key, sizeof key, k1, "t", tpx * 16 + (int)((it->a >> 20) & 15));
            t = texture_b(key, tpx - 2, tpx - 2, paint_tile_text, &ic, 0, (long)it->a);
        }
        translate(model, it->x, -it->y, it->z + hz + it->lift);
        if (it->rot) { axis_angle(t1, 0, 0, 1, it->rot); mul(model, t1, model); }
        draw(box_mesh(it->w / 2, it->h / 2, hz, (it->w < it->h ? it->w : it->h) * 0.12f), model, it->a, 0, 0, t, t ? 1 : 0, 0.18f, 30, 1, 0);
        break;
    }
    case GX_DIE: {
        die_ctx dc;
        float s = it->w;
        dc.kind = it->kind; dc.ink = it->ink; dc.face = it->a;
        keyfmt(key, sizeof key, it->kind ? "C" : "E", "", (int)((it->ink * 31u + it->a) & 0x7fffffff));
        t = texture_of(key, 1024, 512, paint_die, &dc, 1);
        translate(model, it->x, -it->y, it->z + s / 2); qmat(it->q, t1); mul(model, t1, model); scalem(t2, s, s, s); mul(model, t2, model);
        draw(&m_die, model, 0xffffff, 0, 0, t, 2, 0.35f, 50, 1, 0);
        break;
    }
    case GX_QUAD: {
        int shape = it->shape;
        if (shape == GX_RECT) t = texture("#white", 2, 2, paint_white, 0);
        else { keyfmt(key, sizeof key, "#shape", "", shape); t = texture(key, 254, 254, paint_shape, &shape); }
        translate(model, it->x, -it->y, it->z + 0.004f); scalem(t1, it->w, it->h, 1); mul(model, t1, model);
        draw(&m_quad, model, it->a, 0, 0, t, 2, 0, 1, it->alpha ? it->alpha : 1, 1);
        break;
    }
    case GX_TEXT: {
        float size = it->size ? it->size : 0.4f, fs = size * 0.78f, w;
        const tx_atlas *a = tx_atlas_for(fs * ppu, it->weight ? it->weight : 700);
        float k, left;
        if (!a || !it->text) break;
        k = fs / a->px;
        w = tx_width(a, it->text, (int)strlen(it->text)) * k;
        left = it->align == GX_LEFT ? it->x : it->align == GX_RIGHT ? it->x - w : it->x - w / 2;
        if (detail == GX_LOW) {
            /* a string from a sheet, a rectangle on the board */
            const char *str = it->text;
            int rest = (int)strlen(str);
            float pen = 0;
            while (rest > 0) {
                int cnt = 1;
                const tex *st;
                while (cnt < rest && tx_width(a, str, cnt + 1) <= 480) cnt++;
                st = str_tex(a, str, cnt);
                if (st) {
                    float ws = st->su * SHEET;
                    translate(t1, left + (pen - 2) * k + ws * k / 2, -it->y + (a->cell_h / 2.0f - st->yo - st->h / 2.0f) * k, it->z + 0.006f); scalem(t2, ws * k, st->h * k, 1); mul(t1, t2, model);
                    draw(&m_quad, model, it->a, 0, 0, st, 2, 0, 1, it->alpha ? it->alpha : 1, 1);
                }
                pen += tx_width(a, str, cnt);
                str += cnt; rest -= cnt;
            }
            break;
        }
        glMatrixMode(GL_MODELVIEW); glPushMatrix();
        translate(t1, left, -it->y, it->z + 0.006f); scalem(t2, k, -k, 1); mul(t1, t2, model); glMultMatrixf(model);
        /* the glyphs are flipped to read the right way up, which turns their faces away: no culling for them */
        glDisable(GL_CULL_FACE);
        glyph_run(a, it->text, (int)strlen(it->text), it->a, it->alpha ? it->alpha : 1);
        glEnable(GL_CULL_FACE);
        glPopMatrix();
        break;
    }
    default: break;
    }
}

/* ---- recording a scene ---------------------------------------------------------------------------------------------- */
static unsigned hstr(unsigned h, const char *s) { if (!s) return hmix(h, 0xffffu); while (*s) h = hmix(h, (unsigned char)*s++); return h; }
static void item_hash(const gx_item *it, unsigned *pa, unsigned *pb) {
    unsigned a = hmix(0xabcdu, (unsigned)it->t), b = hmix(0x7777u, (unsigned)it->shape);
    int i;
    a = hflt(a, it->x); a = hflt(a, it->y); a = hflt(a, it->z); a = hflt(a, it->w); a = hflt(a, it->h); a = hflt(a, it->d); a = hflt(a, it->r);
    a = hflt(a, it->rot); a = hmix(a, it->a); a = hmix(a, it->b); a = hflt(a, it->alpha); a = hflt(a, it->lift);
    a = hflt(a, it->flip); a = hflt(a, it->ax); a = hflt(a, it->ay);
    for (i = 0; i < 4; i++) b = hflt(b, it->q[i]);
    b = hmix(b, (unsigned)it->kind); b = hmix(b, it->ink); b = hmix(b, it->ink2); b = hmix(b, (unsigned)it->align); b = hmix(b, (unsigned)it->weight);
    b = hflt(b, it->size); b = hflt(b, it->spec); b = hflt(b, it->band); b = hflt(b, it->bottom);
    a = hstr(a, it->text); b = hstr(b, it->sub); a = hstr(a, it->key);
    a = hmix(a, (unsigned)(size_t)it->paint); b = hmix(b, (unsigned)(size_t)it->ctx); b = hmix(b, (unsigned)it->nheights);
    if (it->heights) for (i = 0; i < it->nheights; i++) b = hflt(b, it->heights[i]);
    *pa = a; *pb = b;
}
/* the box of the world an item can be drawn in, and from it the rectangle on the screen it may touch, device pixels */
static void item_box(const gx_item *it, const float *vpm, int X, int Y, int Wd, int Hd, int *out) {
    float x0, x1, y0, y1, z0, z1, e, wd;
    float cx[8][3];
    int i, behind = 0;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    switch (it->t) {
    case GX_BOARD: x0 = 0; x1 = it->w; y0 = -it->h; y1 = 0; z0 = -(it->d ? it->d : 0.3f) - 0.01f; z1 = 0.05f; break;
    case GX_BOX: e = 0.5f * (float)sqrt(it->w * it->w + it->h * it->h) + it->r; x0 = it->x - e; x1 = it->x + e; y0 = -it->y - e; y1 = -it->y + e; z0 = it->z - 0.02f; z1 = it->z + it->d + 0.05f; break;
    case GX_TERRAIN: {
        float mh = 0; int k;
        for (k = 0; k < it->nheights; k++) if (it->heights[k] > mh) mh = it->heights[k];
        x0 = it->x; x1 = it->x + it->nheights; y0 = -it->y - (it->bottom ? it->bottom : 1.5f); y1 = -it->y + mh; z0 = it->z; z1 = it->z + (it->d ? it->d : 2);
        break;
    }
    case GX_DISC: e = it->r * 1.05f; x0 = it->x - e; x1 = it->x + e; y0 = -it->y - e; y1 = -it->y + e; z0 = it->z - 0.1f - e; z1 = it->z + it->h + 2 * e; break;
    case GX_TILE: e = 0.5f * (float)sqrt(it->w * it->w + it->h * it->h) + 0.05f; x0 = it->x - e; x1 = it->x + e; y0 = -it->y - e; y1 = -it->y + e; z0 = it->z - 0.05f; z1 = it->z + it->lift + (it->d ? it->d : 0.18f) + 0.1f; break;
    case GX_DIE: e = 0.9f * it->w; x0 = it->x - e; x1 = it->x + e; y0 = -it->y - e; y1 = -it->y + e; z0 = it->z - 0.4f * it->w; z1 = it->z + 1.4f * it->w; break;
    case GX_QUAD: x0 = it->x - it->w / 2; x1 = it->x + it->w / 2; y0 = -it->y - it->h / 2; y1 = -it->y + it->h / 2; z0 = it->z; z1 = it->z + 0.01f; break;
    case GX_TEXT:
        wd = (it->text ? (float)strlen(it->text) : 0) * (it->size ? it->size : 0.4f) + 0.2f;
        x0 = it->align == GX_LEFT ? it->x : it->align == GX_RIGHT ? it->x - wd : it->x - wd / 2; x1 = x0 + wd;
        e = (it->size ? it->size : 0.4f); y0 = -it->y - e; y1 = -it->y + e; z0 = it->z; z1 = it->z + 0.02f; break;
    case GX_SHADOW: e = it->r * 2.2f * 0.7f; x0 = it->x - e; x1 = it->x + e; y0 = -it->y - e; y1 = -it->y + e; z0 = it->z; z1 = it->z + 0.01f; break;
    default: out[0] = X; out[1] = Y; out[2] = X + Wd; out[3] = Y + Hd; return;
    }
    for (i = 0; i < 8; i++) { cx[i][0] = (i & 1) ? x1 : x0; cx[i][1] = (i & 2) ? y1 : y0; cx[i][2] = (i & 4) ? z1 : z0; }
    for (i = 0; i < 8; i++) {
        float w = vpm[3] * cx[i][0] + vpm[7] * cx[i][1] + vpm[11] * cx[i][2] + vpm[15], q[3];
        if (w < 0.01f) { behind = 1; break; }
        xform(vpm, cx[i], q);
        q[0] = (q[0] + 1) / 2 * Wd + X; q[1] = (1 - q[1]) / 2 * Hd + Y;
        if (q[0] < bx0) bx0 = q[0];
        if (q[0] > bx1) bx1 = q[0];
        if (q[1] < by0) by0 = q[1];
        if (q[1] > by1) by1 = q[1];
    }
    if (behind) { out[0] = X; out[1] = Y; out[2] = X + Wd; out[3] = Y + Hd; return; }
    out[0] = (int)floor(bx0) - 3; out[1] = (int)floor(by0) - 3; out[2] = (int)ceil(bx1) + 3; out[3] = (int)ceil(by1) + 3;
    if (out[0] < X) out[0] = X;
    if (out[1] < Y) out[1] = Y;
    if (out[2] > X + Wd) out[2] = X + Wd;
    if (out[3] > Y + Hd) out[3] = Y + Hd;
}

void gx_scene(float x, float y, float w, float h, const gx_view *v, const gx_item *items, int n, unsigned bg) {
    int X = (int)(x * S + 0.5f), Y = (int)(y * S + 0.5f), Wd = (int)(w * S + 0.5f), Hd = (int)(h * S + 0.5f), i, k, gx0, gx1, gy0, gy1;
    op *o;
    size_t strn = 0;
    char *sp;
    unsigned ha, hb;
    if (Wd < 1) Wd = 1;
    if (Hd < 1) Hd = 1;
    batch_seal();
    sr[0] = X; sr[1] = Y; sr[2] = Wd; sr[3] = Hd;
    cam_fit(v, Wd, Hd);
    if (nops == opcap) { opcap = opcap ? opcap * 2 : 16; ops = (op *)realloc(ops, (size_t)opcap * sizeof *ops); }
    o = &ops[nops++];
    memset(o, 0, sizeof *o);
    o->kind = 1; o->X = X; o->Y = Y; o->Wd = Wd; o->Hd = Hd; o->bg = bg; o->view = *v; o->n = n;
    memcpy(o->viewm, viewm, sizeof viewm); memcpy(o->projm, projm, sizeof projm); memcpy(o->vp, vp, sizeof vp); memcpy(o->inv, inv, sizeof inv);
    o->near_ = near_; o->far_ = far_; o->asp_ = asp_;
    o->ppu = ppu_of(v);
    o->items = (gx_item *)malloc((size_t)(n ? n : 1) * sizeof(gx_item));
    memcpy(o->items, items, (size_t)n * sizeof(gx_item));
    o->ibox = (int *)malloc((size_t)(n ? n : 1) * 4 * sizeof(int));
    for (i = 0; i < n; i++) {
        if (items[i].text) strn += strlen(items[i].text) + 1;
        if (items[i].sub) strn += strlen(items[i].sub) + 1;
        if (items[i].key) strn += strlen(items[i].key) + 1;
    }
    o->strs = (char *)malloc(strn + 1);
    sp = o->strs;
#define KEEP(f) if (o->items[i].f) { size_t l = strlen(o->items[i].f) + 1; memcpy(sp, o->items[i].f, l); o->items[i].f = sp; sp += l; }
    for (i = 0; i < n; i++) { KEEP(text) KEEP(sub) KEEP(key) }
#undef KEEP
    /* the cells: the scene's color and view cover its rectangle, and each item covers where it may draw */
    cells_of((float)X, (float)Y, (float)(X + Wd), (float)(Y + Hd), &gx0, &gx1, &gy0, &gy1);
    ha = hmix(0x5ce4eu, bg); hb = hmix(0x77u, (unsigned)detail);
    ha = hflt(ha, v->w); ha = hflt(ha, v->h); ha = hflt(ha, v->tilt); ha = hflt(ha, v->pad); ha = hflt(ha, v->z); ha = hmix(ha, (unsigned)v->win);
    hb = hflt(hb, v->wx); hb = hflt(hb, v->wy); hb = hflt(hb, v->ww); hb = hflt(hb, v->wh);
    ha = hmix(ha, (unsigned)X); ha = hmix(ha, (unsigned)Y); hb = hmix(hb, (unsigned)Wd); hb = hmix(hb, (unsigned)Hd);
    cells_hash(gx0, gx1, gy0, gy1, ha, hb);
    memset(o->grid, 0, sizeof o->grid);
    {
        int cx, cy;
        for (cy = gy0; cy <= gy1; cy++) for (cx = gx0; cx <= gx1; cx++) o->grid[(cy * GX + cx) / 32] |= 1u << ((cy * GX + cx) % 32);
    }
    for (i = 0; i < n; i++) {
        int *bx = o->ibox + i * 4;
        item_box(&o->items[i], vp, X, Y, Wd, Hd, bx);
        item_hash(&o->items[i], &ha, &hb);
        cells_of((float)bx[0], (float)bx[1], (float)bx[2], (float)bx[3], &gx0, &gx1, &gy0, &gy1);
        cells_hash(gx0, gx1, gy0, gy1, ha, hb);
    }
    (void)k;
}

/* ---- drawing the frame ---------------------------------------------------------------------------------------------- */
static float *gat;
static int gatcap;
/* the scissor: the part being drawn, and a clip or scene rectangle (x, y, w, h) when given */
static void set_scissor(const int *r) {
    int x0 = 0, y0 = 0, x1 = W, y1 = H, on = 0;
    if (has_lim) { x0 = draw_lim[0]; y0 = draw_lim[1]; x1 = x0 + draw_lim[2]; y1 = y0 + draw_lim[3]; on = 1; }
    if (r) {
        if (r[0] > x0) x0 = r[0];
        if (r[1] > y0) y0 = r[1];
        if (r[0] + r[2] < x1) x1 = r[0] + r[2];
        if (r[1] + r[3] < y1) y1 = r[1] + r[3];
        on = 1;
    }
    if (!on) { glDisable(GL_SCISSOR_TEST); return; }
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    glEnable(GL_SCISSOR_TEST);
    glScissor(x0, H - y1, x1 - x0, y1 - y0);
}
static int rect_hit(const float *bb, const int *r) { return !(bb[2] < r[0] || bb[0] > r[0] + r[2] || bb[3] < r[1] || bb[1] > r[1] + r[3]); }
static int box_hit(const int *b, const int *r) { return !(b[2] < r[0] || b[0] > r[0] + r[2] || b[3] < r[1] || b[1] > r[1] + r[3]); }
static void batch_draw(batch *t) {
    const float *vs = t->v;
    int nv = t->nv;
    if (has_lim) {
        int k, m = 0;
        for (k = 0; k < t->nsh; k++) if (rect_hit(t->sh[k].bb, draw_lim)) m += t->sh[k].n;
        if (!m) return;
        if (m != nv) {
            float *o;
            if (m * 8 > gatcap) { gatcap = m * 8 * 2; gat = (float *)realloc(gat, (size_t)gatcap * sizeof *gat); }
            o = gat;
            for (k = 0; k < t->nsh; k++) if (rect_hit(t->sh[k].bb, draw_lim)) { memcpy(o, t->v + (size_t)t->sh[k].off * 8, (size_t)t->sh[k].n * 8 * sizeof *o); o += t->sh[k].n * 8; }
            vs = gat;
            t->px = t->px * m / nv;
            nv = m;
        }
    }
    set_scissor(t->clipped ? t->cr : 0);
    glVertexPointer(2, GL_FLOAT, 32, vs);
    glTexCoordPointer(2, GL_FLOAT, 32, vs + 2);
    glColorPointer(4, GL_FLOAT, 32, vs + 4);
    use_tex(t->tex, 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, nv);
    count(1, nv, nv / 3, t->px);
    count_kind(t->kind, 1);
}
/* a box that is a floor or a wall for the pieces and marks on it: drawn first, before them, as the board is */
static int big_box(const gx_item *it) { return it->t == GX_BOX && (it->w > 3 || it->h > 3); }
static void scene_draw(op *o) {
    gx_item *items = o->items;
    int n = o->n, i, X = o->X, Y = o->Y, Wd = o->Wd, Hd = o->Hd, rr[4];
    float c[3], lp[4], amb[4] = {0.41f, 0.41f, 0.41f, 1}, d0[4] = {0.62f, 0.62f, 0.62f, 1}, d1[4] = {0.11f, 0.11f, 0.11f, 1};
    float s0[4] = {1, 1, 1, 1}, s1[4] = {0, 0, 0, 1}, top, ppu = o->ppu;
    tex *sh;
    sr[0] = X; sr[1] = Y; sr[2] = Wd; sr[3] = Hd;
    memcpy(viewm, o->viewm, sizeof viewm); memcpy(projm, o->projm, sizeof projm); memcpy(vp, o->vp, sizeof vp); memcpy(inv, o->inv, sizeof inv);
    near_ = o->near_; far_ = o->far_; asp_ = o->asp_;
    {
        /* high detail: more than 30 discs in a scene (Reversi) are drawn from the coarser disc, to stay within the triangles of a 16 MB card */
        int nd = 0, q;
        for (q = 0; q < n; q++) if (items[q].t == GX_DISC) nd++;
        disc_lod = detail == GX_HIGH && nd > 30;
    }
    flat_on = 0;
    glViewport(X, H - Y - Hd, Wd, Hd);
    rr[0] = X; rr[1] = Y; rr[2] = Wd; rr[3] = Hd;
    set_scissor(rr);
    rgb(o->bg, c);
    glClearColor(c[0], c[1], c[2], 1);
    glDepthMask(GL_TRUE);
    glClear(detail == GX_LOW ? GL_COLOR_BUFFER_BIT : GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    top = near_ * (float)tan(FOV / 2);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-top * asp_, top * asp_, -top, top, near_, far_);
    glMatrixMode(GL_MODELVIEW); glLoadMatrixf(viewm);
    if (detail != GX_LOW) {
        /* the lights, set through the view, so they stay put as the camera moves */
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
        lp[0] = -0.45f; lp[1] = 0.55f; lp[2] = 0.9f; norm3(lp); lp[3] = 0;
        glLightfv(GL_LIGHT0, GL_POSITION, lp); glLightfv(GL_LIGHT0, GL_DIFFUSE, d0); glLightfv(GL_LIGHT0, GL_SPECULAR, s0);
        lp[0] = 0; lp[1] = 0; lp[2] = 1; lp[3] = 0;
        glLightfv(GL_LIGHT1, GL_POSITION, lp); glLightfv(GL_LIGHT1, GL_DIFFUSE, d1); glLightfv(GL_LIGHT1, GL_SPECULAR, s1);
        glEnable(GL_LIGHT0); glEnable(GL_LIGHT1); glEnable(GL_NORMALIZE); glEnable(GL_COLOR_MATERIAL);
        glEnable(GL_DEPTH_TEST);
    } else glDisable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    lbn = 0;
#define WANT(i) (!has_lim || box_hit(o->ibox + (i) * 4, draw_lim))
    for (i = 0; i < n; i++) if ((items[i].t == GX_BOARD || items[i].t == GX_TERRAIN || (detail != GX_LOW && items[i].t == GX_BOX) || (detail == GX_LOW && big_box(&items[i]))) && WANT(i)) scene_item(&items[i], ppu);
    /* shadows on the board, then marks, then the pieces */
    low_flush();
    glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    sh = texture("#shadow", 126, 126, paint_shadow, 0);
    for (i = 0; i < n; i++) if (items[i].t == GX_SHADOW && WANT(i)) {
        float r = items[i].r * 2.2f, model[16], t1[16];
        translate(model, items[i].x + 0.08f * r, -(items[i].y + 0.06f * r), items[i].z + 0.003f); scalem(t1, r, r, 1); mul(model, t1, model);
        draw(&m_quad, model, 0x000000, 0, 0, sh, 2, 0, 1, items[i].alpha ? items[i].alpha : 0.8f, 1);
    }
    for (i = 0; i < n; i++) if ((items[i].t == GX_QUAD || items[i].t == GX_TEXT) && WANT(i)) scene_item(&items[i], ppu);
    low_flush();
    glDisable(GL_BLEND); glDepthMask(GL_TRUE);
    if (detail != GX_LOW) {
        for (i = 0; i < n; i++) if ((items[i].t == GX_DISC || items[i].t == GX_TILE || items[i].t == GX_DIE) && WANT(i)) scene_item(&items[i], ppu);
    } else {
        /* no depth buffer: the pieces and boxes go in from the farthest to the nearest, each convex and with its back faces left out */
        static int *ord;
        static float *dep;
        static int ordcap;
        int m = 0, j;
        if (n > ordcap) { ordcap = n * 2; ord = (int *)realloc(ord, (size_t)ordcap * sizeof *ord); dep = (float *)realloc(dep, (size_t)ordcap * sizeof *dep); }
        for (i = 0; i < n; i++) if ((items[i].t == GX_DISC || items[i].t == GX_TILE || items[i].t == GX_DIE || (items[i].t == GX_BOX && !big_box(&items[i]))) && WANT(i)) {
            float d = viewm[2] * items[i].x + viewm[6] * -items[i].y + viewm[10] * items[i].z + viewm[14];
            for (j = m; j > 0 && dep[j - 1] > d; j--) { ord[j] = ord[j - 1]; dep[j] = dep[j - 1]; }
            ord[j] = i; dep[j] = d; m++;
        }
        /* the eye looks down -z, so the more negative is the farther, and it comes first */
        for (j = 0; j < m; j++) scene_item(&items[ord[j]], ppu);
        low_flush();
    }
#undef WANT
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_LIGHTING);
    glViewport(0, 0, W, H);
}
static void frame_draw(void) {
    int i, b, k;
    unsigned mask[GWORDS];
    float c[3];
    memset(mask, 0, sizeof mask);
    if (has_lim) {
        int gx0, gx1, gy0, gy1, x, y;
        cells_of((float)draw_lim[0], (float)draw_lim[1], (float)(draw_lim[0] + draw_lim[2]), (float)(draw_lim[1] + draw_lim[3]), &gx0, &gx1, &gy0, &gy1);
        for (y = gy0; y <= gy1; y++) for (x = gx0; x <= gx1; x++) mask[(y * GX + x) / 32] |= 1u << ((y * GX + x) % 32);
    }
    flat_on = 0;
    glViewport(0, 0, W, H);
    set_scissor(0);
    rgb(frame_bg, c);
    glClearColor(c[0], c[1], c[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    for (i = 0; i < nops; i++) {
        op *o = &ops[i];
        if (has_lim) {
            for (k = 0; k < GWORDS; k++) if (o->grid[k] & mask[k]) break;
            if (k == GWORDS) continue;
        }
        if (o->kind == 1) { scene_draw(o); continue; }
        flat();
        glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_COLOR_ARRAY); glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        for (b = 0; b < o->nb; b++) {
            if (has_lim) {
                for (k = 0; k < GWORDS; k++) if (o->b[b].grid[k] & mask[k]) break;
                if (k == GWORDS) continue;
            }
            batch_draw(&o->b[b]);
        }
        glDisableClientState(GL_COLOR_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
}

static int prev_valid, prev_w, prev_h, force_full;
void gx_invalidate(void) { force_full = 1; }

void gx_begin(unsigned bg) {
    int w, h, i;
    pf_size(&w, &h, &S);
    W = (int)(w * S + 0.5f); H = (int)(h * S + 0.5f);
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    if (want_detail >= 0 || want_large >= 0) { apply_detail(want_detail >= 0 ? want_detail : detail, want_large >= 0 ? want_large : large); want_detail = want_large = -1; }
    if (detail == GX_LOW && sheet_failed) sheet_reset();
    frame_no++;
    flat_on = 0;
    nbat = 0;
    for (i = 0; i < nops; i++) {
        op *o = &ops[i];
        int b;
        for (b = 0; b < o->nb; b++) { free(o->b[b].v); free(o->b[b].sh); }
        free(o->b); free(o->items); free(o->strs); free(o->ibox);
    }
    nops = 0;
    memset(&cur_st, 0, sizeof cur_st);
    if (!maxtex_known) {
        GLint m = 0;
        maxtex_known = 1;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m);
        maxtex = 1024;
        if (m >= 64 && m < 1024) { int p = 64; while (p * 2 <= m) p *= 2; maxtex = p; }
        sheet_w = maxtex < 512 ? maxtex : 512; sheet_hc = maxtex < 256 ? maxtex : 256; sheet_ht = maxtex < 512 ? maxtex : 512;
        tx_set_max(maxtex);
    }
    if (!m_quad.v) {
        build_meshes();
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthFunc(GL_LEQUAL);
        glCullFace(GL_BACK);
        glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    }
    frame_bg = bg;
    for (i = 0; i < GX * GY; i++) { cha[i] = hmix(0x1111u, bg); chb[i] = hmix(0x2222u, (unsigned)(W * 7 + H)); }
}

void gx_end(void) {
    int full = 1, nr = 0, rects[8][4], i;
    batch_seal();
    if (detail == GX_LOW && prev_valid && !force_full && prev_w == W && prev_h == H) {
        char kv[8];
        if (pf_param("keep", kv, sizeof kv) >= 0 && kv[0] == '1') full = 0;
    }
    if (!full) {
        int cell[GX * GY], x, y, lab = 0, stack[GX * GY], sp;
        int bx0[GX * GY], by0[GX * GY], bx1[GX * GY], by1[GX * GY];
        for (i = 0; i < GX * GY; i++) cell[i] = (cha[i] != pha[i] || chb[i] != phb[i]) ? -1 : 0;
        for (i = 0; i < GX * GY; i++) if (cell[i] == -1) {
            lab++;
            bx0[lab] = GX; by0[lab] = GY; bx1[lab] = -1; by1[lab] = -1;
            sp = 0; stack[sp++] = i; cell[i] = lab;
            while (sp) {
                int c = stack[--sp], cx = c % GX, cy = c / GX, dx, dy;
                if (cx < bx0[lab]) bx0[lab] = cx;
                if (cx > bx1[lab]) bx1[lab] = cx;
                if (cy < by0[lab]) by0[lab] = cy;
                if (cy > by1[lab]) by1[lab] = cy;
                for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
                    int nx = cx + dx, ny = cy + dy;
                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && cell[ny * GX + nx] == -1) { cell[ny * GX + nx] = lab; stack[sp++] = ny * GX + nx; }
                }
            }
        }
        (void)x; (void)y;
        if (lab > 8) {
            /* too many parts: one rectangle round them all */
            int k;
            for (k = 2; k <= lab; k++) {
                if (bx0[k] < bx0[1]) bx0[1] = bx0[k];
                if (by0[k] < by0[1]) by0[1] = by0[k];
                if (bx1[k] > bx1[1]) bx1[1] = bx1[k];
                if (by1[k] > by1[1]) by1[1] = by1[k];
            }
            lab = 1;
        }
        for (i = 1; i <= lab; i++) {
            rects[nr][0] = bx0[i] * W / GX; rects[nr][1] = by0[i] * H / GY;
            rects[nr][2] = ((bx1[i] + 1) * W + GX - 1) / GX - rects[nr][0]; rects[nr][3] = ((by1[i] + 1) * H + GY - 1) / GY - rects[nr][1];
            nr++;
        }
    }
    if (full) { has_lim = 0; frame_draw(); }
    else for (i = 0; i < nr; i++) { has_lim = 1; memcpy(draw_lim, rects[i], sizeof draw_lim); frame_draw(); }
    has_lim = 0;
    memcpy(pha, cha, sizeof pha); memcpy(phb, chb, sizeof phb);
    prev_valid = 1; prev_w = W; prev_h = H; force_full = 0;
    if (frame_no % 300 == 0) sweep();
    glFlush();
    last_st = cur_st;
    last_st.tex_bytes = tex_held + tx_bytes() + sheets_bytes();
    last_st.sheet_used = sheet_used;
    { int q; for (q = 0; q < nsheets; q++) { if (sheets[q].kind == SH_TEXT) last_st.sheets_t++; else last_st.sheets_c++; } }
    {
        int aw, ah;
        last_st.ntex = tx_count() + nsheets;
        tx_largest(&aw, &ah);
        last_st.tex_w = aw; last_st.tex_h = ah;
        for (i = 0; i < TEXES; i++) if (texes[i].id) {
            last_st.ntex++;
            if (texes[i].w * texes[i].h > last_st.tex_w * last_st.tex_h) { last_st.tex_w = texes[i].w; last_st.tex_h = texes[i].h; }
        }
    }
}
