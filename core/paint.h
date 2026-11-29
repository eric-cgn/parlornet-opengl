/* ParlorNet Play's core: a small painter for textures. It paints shapes into RGBA images in the core's own code,
 * so a board, a tile or a die looks the same, pixel for pixel, on every platform. Shapes are filled polygons
 * (several contours in one, nonzero winding) with antialiased edges, in a solid color or a linear or radial
 * gradient, and composited over the image with their alpha. */
#ifndef PN_PAINT_H
#define PN_PAINT_H

typedef struct {
    int w, h;
    unsigned char *px;          /* w * h * 4 bytes, RGBA, rows from the top */
} pn_image;

#define PN_STOPS 4
typedef struct {
    int kind;                   /* PN_SOLID, PN_LINEAR or PN_RADIAL */
    float x0, y0, x1, y1;       /* a linear gradient's ends; a radial one's center (x0, y0) */
    float r0, r1;               /* a radial gradient's inner and outer radius */
    int n;                      /* stops */
    float at[PN_STOPS];
    float rgba[PN_STOPS][4];    /* 0 to 1, not premultiplied */
} pn_paint;
#define PN_SOLID 0
#define PN_LINEAR 1
#define PN_RADIAL 2

/* A path: points, and where each contour ends. */
#define PN_PATH_MAX 2048
#define PN_CONTOURS 16
typedef struct {
    float x[PN_PATH_MAX], y[PN_PATH_MAX];
    int n;
    int end[PN_CONTOURS];       /* the index after each contour's last point */
    int nc;
} pn_path;

int pn_image_new(pn_image *im, int w, int h);
void pn_image_free(pn_image *im);
void pn_image_clear(pn_image *im, float r, float g, float b, float a);

/* Copies src into dst at (x, y), and copies its edge one pixel out all round: the gutter that keeps a texture's
 * filter from reaching past the picture. */
void pn_image_place(pn_image *dst, const pn_image *src, int x, int y);
/* the gutter round the w by h picture at (x, y) in im: its edge copied one pixel out */
void pn_image_gutter(pn_image *im, int x, int y, int w, int h);

/* paints */
pn_paint pn_solid(unsigned rgb, float alpha);
pn_paint pn_linear(float x0, float y0, float x1, float y1, unsigned rgb0, float a0, unsigned rgb1, float a1);
pn_paint pn_radial(float x, float y, float r0, float r1, unsigned rgb0, float a0, unsigned rgb1, float a1);
void pn_paint_stop(pn_paint *p, float at, unsigned rgb, float alpha);   /* adds a stop between the ends */

/* paths */
void pn_path_begin(pn_path *p);
void pn_path_point(pn_path *p, float x, float y);
void pn_path_close(pn_path *p);            /* ends the contour */
void pn_path_rect(pn_path *p, float x, float y, float w, float h);
void pn_path_round(pn_path *p, float x, float y, float w, float h, float r);
void pn_path_ellipse(pn_path *p, float cx, float cy, float rx, float ry, int reverse);
/* a ring: the band between two circles about (cx, cy) */
void pn_path_ring(pn_path *p, float cx, float cy, float r, float width);
/* a line from (x0, y0) to (x1, y1), width wide, as a contour */
void pn_path_line(pn_path *p, float x0, float y0, float x1, float y1, float width);

void pn_fill(pn_image *im, const pn_path *p, const pn_paint *paint);
/* conveniences */
void pn_fill_rect(pn_image *im, float x, float y, float w, float h, const pn_paint *paint);
void pn_fill_circle(pn_image *im, float cx, float cy, float r, const pn_paint *paint);

/* A glyph mask (8-bit coverage, mw by mh) composited in a color at (x, y), scaled by s. */
void pn_blit_mask(pn_image *im, const unsigned char *mask, int mw, int mh, int stride, float x, float y, float s,
                  unsigned rgb, float alpha);

#endif
