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
#define MAXTEX 1024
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
static int pot(int n) { int p = 1; while (p < n && p < MAXTEX) p *= 2; return p; }

/* ---- meshes ------------------------------------------------------------------------------------------------------
 * Each vertex: position (3), normal (3), uv (2), and a tag: 1 on a disc's upper half and a box's top. The
 * triangles are kept in two runs, the untagged then the tagged, so either part can be drawn alone. */
typedef struct {
    float *v;
    unsigned short *i;
    int nv, n0, n1;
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
static void disc_mesh(mesh *m, int seg, float bev) {
    float prof[2][9][5];
    int np[2], s, k, i, j, A = 6;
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
static mesh m_quad, m_disc, m_die, m_terrain;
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
    rounded_box(&boxes[old].m, hx, hy, hz, r, 4, 0);
    boxes[old].used = frame_no;
    return &boxes[old].m;
}

/* ---- what a frame costs ------------------------------------------------------------------------------------------ */
static gx_stats cur_st, last_st;
static long tex_held;
static float run_k = 1;
const gx_stats *gx_stats_last(void) { return &last_st; }
static void count(long calls, long verts, long tris, double px) { cur_st.calls += calls; cur_st.verts += verts; cur_st.tris += tris; cur_st.px += (long)px; }

/* ---- textures: painted once, kept while used ---------------------------------------------------------------------- */
#define TEXES 512
typedef struct { char key[80]; GLuint id; int used; float su, sv, ou, ov; long bytes; int w, h; } tex;  /* the picture's place in it */
static tex texes[TEXES];
static long last_up;
static int last_w, last_h;
static GLuint upload(const pn_image *im) {
    GLuint id;
    last_up = (long)im->w * im->h * 4;
    last_w = im->w; last_h = im->h;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im->w, im->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im->px);
    tex_held += (long)im->w * im->h * 4;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    return id;
}
static tex *tex_find(const char *key) {
    int i;
    for (i = 0; i < TEXES; i++) if (texes[i].id && !strcmp(texes[i].key, key)) { texes[i].used = frame_no; return &texes[i]; }
    return 0;
}
static tex *tex_slot(const char *key) {
    int i, old = -1;
    for (i = 0; i < TEXES; i++) {
        if (!texes[i].id) { old = i; break; }
        if (old < 0 || texes[i].used < texes[old].used) old = i;
    }
    if (texes[old].id) glDeleteTextures(1, &texes[old].id);
    memset(&texes[old], 0, sizeof texes[old]);
    strncpy(texes[old].key, key, sizeof texes[old].key - 1);
    texes[old].used = frame_no; texes[old].su = 1; texes[old].sv = 1; texes[old].ou = 0; texes[old].ov = 0;
    return &texes[old];
}
/* A texture whose picture paint(im, ctx) paints at w by h (each at most 1022): the picture goes into a power-of-two
 * image inside a one-pixel gutter that copies its edge, and the texture matrix maps 0-1 onto the picture.
 * raw: the image is w by h already, powers of two, with gutters of its own (a die's faces). */
typedef void (*painter)(pn_image *im, void *ctx);
static tex *texture_of(const char *key, int w, int h, painter paint, void *ctx, int raw) {
    tex *t = tex_find(key);
    pn_image im, po;
    if (t) return t;
    if (pn_image_new(&im, w, h)) return 0;
    paint(&im, ctx);
    t = tex_slot(key);
    if (raw) { t->id = upload(&im); t->bytes = last_up; t->w = last_w; t->h = last_h; pn_image_free(&im); return t; }
    if (pn_image_new(&po, pot(w + 2), pot(h + 2))) { pn_image_free(&im); t->key[0] = 0; return 0; }
    pn_image_place(&po, &im, 1, 1);
    pn_image_free(&im);
    t->id = upload(&po);
    t->bytes = last_up; t->w = last_w; t->h = last_h;
    t->su = (float)w / po.w; t->sv = (float)h / po.h; t->ou = 1.0f / po.w; t->ov = 1.0f / po.h;
    pn_image_free(&po);
    return t;
}
static tex *texture(const char *key, int w, int h, painter paint, void *ctx) { return texture_of(key, w, h, paint, ctx, 0); }
static void sweep(void) {
    int i;
    for (i = 0; i < TEXES; i++)
        if (texes[i].id && texes[i].key[0] != '#' && frame_no - texes[i].used > 600) { glDeleteTextures(1, &texes[i].id); texes[i].id = 0; tex_held -= texes[i].bytes; }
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

void gx_begin(unsigned bg) {
    int w, h;
    float c[3];
    pf_size(&w, &h, &S);
    W = (int)(w * S + 0.5f); H = (int)(h * S + 0.5f);
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    frame_no++;
    flat_on = 0;
    memset(&cur_st, 0, sizeof cur_st);
    if (!m_quad.v) {
        quad_mesh(&m_quad); disc_mesh(&m_disc, 48, 0.28f); rounded_box(&m_die, 0.5f, 0.5f, 0.5f, 0.11f, 6, 1);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthFunc(GL_LEQUAL);
        glCullFace(GL_BACK);
        glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    }
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, W, H);
    rgb(bg, c);
    glClearColor(c[0], c[1], c[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void gx_end(void) {
    if (frame_no % 300 == 0) sweep();
    glFlush();
    last_st = cur_st;
    last_st.tex_bytes = tex_held + tx_bytes();
    {
        int i, aw, ah;
        last_st.ntex = tx_count();
        tx_largest(&aw, &ah);
        last_st.tex_w = aw; last_st.tex_h = ah;
        for (i = 0; i < TEXES; i++) if (texes[i].id) {
            last_st.ntex++;
            if (texes[i].w * texes[i].h > last_st.tex_w * last_st.tex_h) { last_st.tex_w = texes[i].w; last_st.tex_h = texes[i].h; }
        }
    }
}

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

static float poly[2 * 200], ring[2 * 400];
static int segs_of(float r) {
    int seg = r > 0 ? (int)(r / 1.5f) : 0;
    if (seg > 10) seg = 10;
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
static void fan(int n, unsigned c, float a) {
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, poly);
    color(c, a); use_tex(0, 0, 0);
    glDrawArrays(GL_TRIANGLE_FAN, 0, n);
    {
        int i;
        float x0 = poly[0], x1 = poly[0], y0 = poly[1], y1 = poly[1];
        for (i = 1; i < n; i++) {
            if (poly[i * 2] < x0) x0 = poly[i * 2];
            if (poly[i * 2] > x1) x1 = poly[i * 2];
            if (poly[i * 2 + 1] < y0) y0 = poly[i * 2 + 1];
            if (poly[i * 2 + 1] > y1) y1 = poly[i * 2 + 1];
        }
        count(1, n, n - 2, (double)(x1 - x0) * (y1 - y0) * 0.95);
    }
}
/* the band between a rounded rectangle and the one L inside it, as a strip */
static void band(float X, float Y, float Wd, float Hd, float r, float L, unsigned c, float a) {
    float inner[2 * 200], ri = r - L > 0 ? r - L : 0;
    int seg = segs_of(r), n, i;
    n = outline_into(poly, X, Y, Wd, Hd, r, seg);
    outline_into(inner, X + L, Y + L, Wd - 2 * L, Hd - 2 * L, ri, seg);
    for (i = 0; i <= n; i++) {
        int k = i % n;
        ring[i * 4] = poly[k * 2]; ring[i * 4 + 1] = poly[k * 2 + 1];
        ring[i * 4 + 2] = inner[k * 2]; ring[i * 4 + 3] = inner[k * 2 + 1];
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, ring);
    color(c, a); use_tex(0, 0, 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 2 * (n + 1));
    count(1, 2 * (n + 1), 2 * n, (double)(Wd + Hd) * 2 * L);
}
void gx_rect(float x, float y, float w, float h, const gx_box *b) {
    float X = x * S, Y = y * S, Wd = w * S, Hd = h * S, r = b->radius * S, L = b->line * S, a = b->alpha ? b->alpha : 1;
    if (w <= 0 || h <= 0) return;
    if (r > Wd / 2) r = Wd / 2;
    if (r > Hd / 2) r = Hd / 2;
    flat();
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
static float clipr[4];
static int clipped;
void gx_clip(float x, float y, float w, float h) {
    int X = (int)floor(x * S), Y = (int)floor(y * S), Wd = (int)ceil(w * S), Hd = (int)ceil(h * S);
    clipr[0] = x; clipr[1] = y; clipr[2] = w; clipr[3] = h; clipped = 1;
    if (Wd < 0) Wd = 0;
    if (Hd < 0) Hd = 0;
    glEnable(GL_SCISSOR_TEST);
    glScissor(X, H - Y - Hd, Wd, Hd);
}
void gx_unclip(void) { clipped = 0; glDisable(GL_SCISSOR_TEST); }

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
        }
        /* the next part goes on where this one ended */
        glTranslatef(pen, 0, 0);
        pen = 0;
        s += m; n -= m;
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
}
float gx_measure_n(const char *s, int n, float size, int weight) {
    const tx_atlas *a = tx_atlas_for(size * S, weight);
    if (!a) return 0;
    return tx_width(a, s, n) * (size * S / a->px) / S;
}
float gx_measure(const char *s, float size, int weight) { return gx_measure_n(s, (int)strlen(s), size, weight); }
float gx_text(const char *s, float x, float y, float size, int weight, unsigned c, float alpha, int align) {
    const tx_atlas *a;
    float k, w, left;
    int n = (int)strlen(s);
    if (!n) return 0;
    a = tx_atlas_for(size * S, weight);
    if (!a) return 0;
    flat();
    k = size * S / a->px;
    run_k = k;
    w = tx_width(a, s, n) * k;
    left = align == GX_CENTER ? x * S - w / 2 : align == GX_RIGHT ? x * S - w : x * S;
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glTranslatef((float)floor(left + 0.5f), (float)floor(y * S + 0.5f), 0); glScalef(k, k, 1);
    glyph_run(a, s, n, c, alpha ? alpha : 1);
    glPopMatrix();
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
    tex *t = texture("#glow", 254, 254, paint_glow, 0);
    if (!t) return;
    flat();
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
    flat();
    flat_quad(t, X0, Y0, X0 + Sz, Y0 + Sz, c, alpha);
}
static void flat_quad(const tex *t, float X0, float Y0, float X1, float Y1, unsigned c, float alpha) {
    float v[4 * 5];
    v[0] = X0; v[1] = Y0; v[2] = 0; v[3] = 0; v[4] = 0;
    v[5] = X1; v[6] = Y0; v[7] = 0; v[8] = 1; v[9] = 0;
    v[10] = X1; v[11] = Y1; v[12] = 0; v[13] = 1; v[14] = 1;
    v[15] = X0; v[16] = Y1; v[17] = 0; v[18] = 0; v[19] = 1;
    glEnableClientState(GL_VERTEX_ARRAY); glVertexPointer(3, GL_FLOAT, 20, v);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY); glTexCoordPointer(2, GL_FLOAT, 20, v + 3);
    color(c, alpha ? alpha : 1); use_tex(t->id, 0, t);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    count(1, 4, 2, (double)(X1 - X0) * (Y1 - Y0));
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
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
static float ppu_of(const gx_view *v) {
    float a, ay, b, by, d;
    gx_project(v->w / 2, v->h / 2, 0, &a, &ay);
    gx_project(v->w / 2 + 1, v->h / 2, 0, &b, &by);
    d = (float)fabs(b - a) * S;
    return d < 8 ? 8 : d;
}

/* draws mesh m with model matrix model. tex_where: 1 the texture on the tagged part, in DECAL; 2 on all of it, in
 * MODULATE. b: the untagged part's color, or 0 for a. */
static void draw(const mesh *m, const float *model, unsigned a, unsigned b, int has_b, const tex *t, int tex_where,
                 float spec, float shine, float alpha, int unlit) {
    float sp[4];
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glMultMatrixf(model);
    if (unlit) glDisable(GL_LIGHTING);
    else {
        glEnable(GL_LIGHTING);
        sp[0] = sp[1] = sp[2] = spec; sp[3] = 1;
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, sp); glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shine);
    }
    glEnableClientState(GL_VERTEX_ARRAY); glVertexPointer(3, GL_FLOAT, 36, m->v);
    glEnableClientState(GL_NORMAL_ARRAY); glNormalPointer(GL_FLOAT, 36, m->v + 3);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY); glTexCoordPointer(2, GL_FLOAT, 36, m->v + 6);
    glDisableClientState(GL_COLOR_ARRAY);
    if (tex_where == 2 || (!has_b && !t)) {
        color(a, alpha);
        use_tex(tex_where == 2 && t ? t->id : 0, 0, tex_where == 2 ? t : 0);
        glDrawElements(GL_TRIANGLES, m->n0 + m->n1, GL_UNSIGNED_SHORT, m->i);
    } else {
        if (m->n0) { color(has_b ? b : a, alpha); use_tex(0, 0, 0); glDrawElements(GL_TRIANGLES, m->n0, GL_UNSIGNED_SHORT, m->i); }
        if (m->n1) { color(a, alpha); use_tex(t ? t->id : 0, 1, t); glDrawElements(GL_TRIANGLES, m->n1, GL_UNSIGNED_SHORT, m->i + m->n0); }
    }
    {
        /* the pixels: the box that the mesh's unit-cube corners cover on the screen, at 55% */
        float mv[16], c8[3], bx0 = 1e9f, bx1 = -1e9f, by0 = 1e9f, by1 = -1e9f;
        int i;
        mul(vp, model, mv);
        for (i = 0; i < 8; i++) {
            float p[3];
            p[0] = (i & 1) ? 0.5f : -0.5f; p[1] = (i & 2) ? 0.5f : -0.5f; p[2] = (i & 4) ? 0.5f : -0.5f;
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
        count((m->n0 && m->n1 && !(tex_where == 2 || (!has_b && !t))) ? 2 : 1, m->n0 + m->n1, (m->n0 + m->n1) / 3,
              bx1 > bx0 && by1 > by0 ? (double)(bx1 - bx0) * (by1 - by0) * 0.25 * W * H * (sr[2] > 0 ? (double)sr[2] * sr[3] / ((double)W * H) : 1) * 0.55 : 0);
    }
    glDisableClientState(GL_NORMAL_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glPopMatrix();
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
#define STEP (MAXTEX - 2)
static void board_top(const gx_item *it, float ppu) {
    int res = (int)(((it->w > it->h ? it->w : it->h) * ppu) + 0.5f), pw, ph, tx, ty;
    char key[80], k2[80];
    item_ctx ic;
    pn_image full;
    int painted = 0;
    if (res < 512) res = 512;
    if (res > 4096) res = 4096;
    pw = (int)(res * it->w / (it->w > it->h ? it->w : it->h) + 0.5f);
    ph = (int)(res * it->h / (it->w > it->h ? it->w : it->h) + 0.5f);
    keyfmt(key, sizeof key, "B", it->key, pw * 10000 + ph);
    ic.it = it;
    full.px = 0;
    for (ty = 0; ty < ph; ty += STEP) for (tx = 0; tx < pw; tx += STEP) {
        int w = pw - tx < STEP ? pw - tx : STEP, h = ph - ty < STEP ? ph - ty : STEP;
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
            t->id = upload(&part);
            t->bytes = last_up; t->w = last_w; t->h = last_h;
            t->su = (float)w / part.w; t->sv = (float)h / part.h; t->ou = 1.0f / part.w; t->ov = 1.0f / part.h;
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
        if (it->paint) { keyfmt(key, sizeof key, "X", it->key, 512); t = texture(key, 510, 510, paint_item, &ic); }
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
            t = texture(key, 254, 254, paint_mark, &ic);
        }
        draw(&m_disc, model, it->a, it->b, it->b != it->a && it->b, t, t ? 1 : 0, it->spec ? it->spec : 0.45f, 60, 1, 0);
        break;
    }
    case GX_TILE: {
        float hz = (it->d ? it->d : 0.18f) / 2, mx = it->w > it->h ? it->w : it->h;
        int tpx = pot((int)(mx * ppu * 1.2f));
        if (tpx < 32) tpx = 32;
        if (tpx > 512) tpx = 512;
        if (it->paint) { keyfmt(key, sizeof key, "P", it->key, tpx); t = texture(key, tpx - 2, (int)((tpx - 2) * it->h / it->w + 0.5f), paint_item, &ic); }
        else if (it->text) {
            char k1[48];
            keyfmt(k1, sizeof k1, it->text, it->sub, (int)(it->ink & 0xffffff));
            keyfmt(key, sizeof key, k1, "t", tpx * 16 + (int)((it->a >> 20) & 15));
            t = texture(key, tpx - 2, tpx - 2, paint_tile_text, &ic);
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

void gx_scene(float x, float y, float w, float h, const gx_view *v, const gx_item *items, int n, unsigned bg) {
    int X = (int)(x * S + 0.5f), Y = (int)(y * S + 0.5f), Wd = (int)(w * S + 0.5f), Hd = (int)(h * S + 0.5f), i;
    float c[3], lp[4], amb[4] = {0.41f, 0.41f, 0.41f, 1}, d0[4] = {0.62f, 0.62f, 0.62f, 1}, d1[4] = {0.11f, 0.11f, 0.11f, 1};
    float s0[4] = {1, 1, 1, 1}, s1[4] = {0, 0, 0, 1}, top, ppu;
    tex *sh;
    if (Wd < 1) Wd = 1;
    if (Hd < 1) Hd = 1;
    sr[0] = X; sr[1] = Y; sr[2] = Wd; sr[3] = Hd;
    flat_on = 0;
    glViewport(X, H - Y - Hd, Wd, Hd);
    glEnable(GL_SCISSOR_TEST); glScissor(X, H - Y - Hd, Wd, Hd);
    rgb(bg, c);
    glClearColor(c[0], c[1], c[2], 1);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    cam_fit(v, Wd, Hd);
    top = near_ * (float)tan(FOV / 2);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-top * asp_, top * asp_, -top, top, near_, far_);
    glMatrixMode(GL_MODELVIEW); glLoadMatrixf(viewm);
    /* the lights, set through the view, so they stay put as the camera moves */
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    lp[0] = -0.45f; lp[1] = 0.55f; lp[2] = 0.9f; norm3(lp); lp[3] = 0;
    glLightfv(GL_LIGHT0, GL_POSITION, lp); glLightfv(GL_LIGHT0, GL_DIFFUSE, d0); glLightfv(GL_LIGHT0, GL_SPECULAR, s0);
    lp[0] = 0; lp[1] = 0; lp[2] = 1; lp[3] = 0;
    glLightfv(GL_LIGHT1, GL_POSITION, lp); glLightfv(GL_LIGHT1, GL_DIFFUSE, d1); glLightfv(GL_LIGHT1, GL_SPECULAR, s1);
    glEnable(GL_LIGHT0); glEnable(GL_LIGHT1); glEnable(GL_NORMALIZE); glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE);
    ppu = ppu_of(v);
    glDisable(GL_BLEND);
    for (i = 0; i < n; i++) if (items[i].t == GX_BOARD || items[i].t == GX_BOX || items[i].t == GX_TERRAIN) scene_item(&items[i], ppu);
    /* shadows on the board, then marks, then the pieces */
    glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    sh = texture("#shadow", 126, 126, paint_shadow, 0);
    for (i = 0; i < n; i++) if (items[i].t == GX_SHADOW) {
        float r = items[i].r * 2.2f, model[16], t1[16];
        translate(model, items[i].x + 0.08f * r, -(items[i].y + 0.06f * r), items[i].z + 0.003f); scalem(t1, r, r, 1); mul(model, t1, model);
        draw(&m_quad, model, 0x000000, 0, 0, sh, 2, 0, 1, items[i].alpha ? items[i].alpha : 0.8f, 1);
    }
    for (i = 0; i < n; i++) if (items[i].t == GX_QUAD || items[i].t == GX_TEXT) scene_item(&items[i], ppu);
    glDisable(GL_BLEND); glDepthMask(GL_TRUE);
    for (i = 0; i < n; i++) if (items[i].t == GX_DISC || items[i].t == GX_TILE || items[i].t == GX_DIE) scene_item(&items[i], ppu);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_LIGHTING);
    glViewport(0, 0, W, H);
    if (clipped) gx_clip(clipr[0], clipr[1], clipr[2], clipr[3]);
}
