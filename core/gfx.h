/* ParlorNet Play's core: drawing. A game's board in 3D (a scene of items in board units) and the interface's flat
 * boxes, text and icons over it, all through OpenGL 1.1's core (pn_gl.h). */
#ifndef PN_GFX_H
#define PN_GFX_H

#include "paint.h"

/* ---- a frame ---- */
void gx_begin(unsigned bg);
void gx_end(void);
float gx_w(void);               /* the surface's size in points */
float gx_h(void);
float gx_scale(void);           /* device pixels to a point */

/* ---- flat shapes, in points from the top left ---- */
typedef struct {
    unsigned color;             /* 0xRRGGBB */
    float alpha;                /* 0 means 1; use GX_CLEAR for none */
    float radius;
    float line;                 /* an edge this wide, in edge's color */
    unsigned edge;
    float edge_alpha;
    int fill;                   /* 0: filled; GX_NOFILL: only the edge */
} gx_box;
#define GX_NOFILL 1
void gx_rect(float x, float y, float w, float h, const gx_box *b);
void gx_fill(float x, float y, float w, float h, unsigned color, float alpha, float radius);
#define GX_LEFT 0
#define GX_CENTER 1
#define GX_RIGHT 2
/* a line of text, its middle at y; returns its width in points */
float gx_text(const char *s, float x, float y, float size, int weight, unsigned color, float alpha, int align);
float gx_measure(const char *s, float size, int weight);
/* the first n characters' width */
float gx_measure_n(const char *s, int n, float size, int weight);
/* the background's soft light, over the whole surface w by h */
void gx_glow(float w, float h);
/* only what falls inside the rectangle is drawn, until gx_unclip() */
void gx_clip(float x, float y, float w, float h);
void gx_unclip(void);

/* icons, drawn with the painter once for each size */
enum { GX_I_CHAT = 1, GX_I_FULL, GX_I_UNFULL, GX_I_GEAR, GX_I_CLOSE, GX_I_BACK, GX_I_PULSE, GX_I_MOTD, GX_I_CHECK, GX_I_PLAY,
       GX_I_BRAND, GX_I_MENU, GX_I_PLUS, GX_I_MINUS, GX_I_FIT, GX_I_LOBBY };
void gx_icon(int icon, float x, float y, float size, unsigned color, float alpha);

/* ---- a scene: a game's board ----
 * Items in board units, x right, y down the screen, z up from the table. */
enum { GX_BOARD = 1, GX_BOX, GX_TERRAIN, GX_DISC, GX_TILE, GX_DIE, GX_QUAD, GX_TEXT, GX_SHADOW };
enum { GX_RECT = 0, GX_ROUND, GX_DOT, GX_RING, GX_FRAME };
typedef void (*gx_painter)(pn_image *im, void *ctx);
typedef struct {
    int t;
    float x, y, z, w, h, d, r;  /* r: a box's corner, a disc's radius, a shadow's radius */
    float rot;                  /* a box or tile's turn about the vertical */
    unsigned a, b;              /* colors: a disc's top and bottom; a box's color in a; a terrain's surface and body */
    float alpha;
    int shape;                  /* a quad's */
    float lift;                 /* a tile's */
    float flip, ax, ay;         /* a disc turning over, about the axis (ax, ay) */
    float q[4];                 /* a die's orientation */
    int kind;                   /* a die: 0 pips, 1 the doubling cube; a disc: 1 rings on its top */
    unsigned ink, ink2;         /* a disc's rings, a die's pips, a tile's letter and its small number */
    const char *text;           /* a tile's letter, a disc's number, a label */
    const char *sub;            /* a tile's small number */
    int align, weight;          /* a label's */
    float size;                 /* a label's size */
    float spec;                 /* a highlight's strength; 0 means the item's usual */
    const char *key;            /* what a paint function paints, for its texture */
    gx_painter paint;           /* a board's or a tile's face, or a box's top */
    void *ctx;
    const float *heights;       /* a terrain's, one per unit column */
    int nheights;
    float band, bottom;         /* a terrain's */
} gx_item;
typedef struct {
    float w, h, tilt, pad, z;
    int win;                    /* 1: show only wx, wy, ww, wh (a board that zooms) */
    float wx, wy, ww, wh;
} gx_view;
void gx_scene(float x, float y, float w, float h, const gx_view *v, const gx_item *items, int n, unsigned bg);
/* a point in the last scene's rectangle, in points from the surface's top left, to board units at height z */
void gx_unproject(float px, float py, float z, float *bx, float *by);
void gx_project(float bx, float by, float z, float *px, float *py);
/* where the board's four corners (0, 0), (w, 0), (w, h) and (0, h), raised to height z, would land if the scene were drawn
 * in the rectangle (x, y, w, h): eight numbers in points. It changes nothing that gx_project and gx_unproject use. */
void gx_outline(const gx_view *v, float x, float y, float w, float h, float z, float *out);

/* a quaternion that shows face n (1-6) of a die on top, turned by spin about the vertical */
void gx_die_face(int n, float spin, float *q);
void gx_quat(float ax, float ay, float az, float angle, float *q);
void gx_qmul(const float *a, const float *b, float *o);

/* the graphics detail, one of GX_LOW and GX_HIGH (docs/platform.md says what each is for). It sets how many segments the rounded shapes and the lit meshes have, how the textures are
 * laid out, and how many sizes of glyph atlas are made. A change takes effect from the next frame. */
enum { GX_LOW = 0, GX_HIGH };
void gx_set_detail(int level);
/* Large textures, on or off, apart from the detail: bigger pictures in the same shapes, with the same number of triangles. At Low the pictures are a quarter wider
 * and taller. At High they are held at 32 bits, a die's faces are twice as wide and as high, and the glyph atlases keep 8 bits of coverage. A change takes
 * effect from the next frame. */
void gx_set_large(int on);
int gx_large(void);
/* the screen's picture is no longer what the core drew (the window was uncovered, say): the next frame is drawn whole */
void gx_invalidate(void);
/* the card or its drawing context changed (a new window, a test): ask it for its largest texture again, and make every texture and mesh anew */
void gx_reread_limits(void);
int gx_detail(void);

/* what a frame cost (verts are the vertices sent to be transformed: a mesh counts its own, once for each draw), for the budget in docs/platform.md and for the debug line: draw calls, vertices and triangles
 * sent, an estimate of the pixels filled with overdraw counted (rectangles and glyphs exactly, a mesh by the box its
 * corners cover, shaded at 55%), and the bytes of textures held. gx_stats_last is the last frame that ended. */
typedef struct { long calls, verts, tris, px, tex_bytes, lit, sheet_used; int ntex, tex_w, tex_h, text_calls, rect_calls, mesh_calls, sheets_c, sheets_t; } gx_stats;    /* ntex: textures alive; tex_w, tex_h: the largest */
const gx_stats *gx_stats_last(void);

/* colors */
unsigned gx_shade(unsigned rgb, float t);       /* t > 0 lighter, t < 0 darker */
unsigned gx_mix(unsigned a, unsigned b, float t);

#endif
