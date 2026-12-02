/* ParlorNet Play's core: text from glyph atlases. The platform rasterizes the glyphs of a size and weight once
 * (pf_glyphs); the core keeps the atlas as a texture for drawing and as a coverage image for painting text into
 * other textures. The characters are printable ASCII, which is all the protocol carries, and a few marks of Play's
 * own, written in the core's strings as the byte codes below. */
#ifndef PN_TEXT_H
#define PN_TEXT_H

#include "pn_gl.h"
#include "paint.h"

#define TX_ELLIPSIS "\x80"      /* ... as one character */
#define TX_DASH "\x81"          /* an en dash */
#define TX_BULLET "\x82"
#define TX_TIMES "\x83"
#define TX_MINUS "\x84"
#define TX_CHECK "\x85"
#define TX_PLAY "\x86"          /* a triangle pointing right */
#define TX_STAR "\x87"
#define TX_LEFT "\x88"          /* a triangle pointing left */
#define TX_DOWN "\x89"
#define TX_UP "\x8a"
#define TX_DEG "\x8b"           /* a degree sign */
#define TX_DOT "\x8c"           /* a middle dot */
#define TX_EXTRA 13

/* added to a weight: the face for headings, or the fixed-pitch face */
#define TX_SERIF 0x1000
#define TX_MONO 0x2000

typedef struct { int x, y, cw; float adv; } tx_glyph;
typedef struct {
    int px, weight, face, w, h, cell_h;
    GLuint tex;
    unsigned char *mask;        /* w * h coverage */
    tx_glyph g[95 + TX_EXTRA];
} tx_atlas;

/* the atlas nearest above px device pixels, in weight 400, 600 or 700, with TX_SERIF added for the face for
 * headings (0 if the platform could not make it) */
const tx_atlas *tx_atlas_for(float px, int weight);
const tx_glyph *tx_glyph_of(const tx_atlas *a, unsigned char c);
/* the width in device pixels of the first n characters of s drawn at want pixels, the same at every graphics detail (for layout) */
float tx_measure(const char *s, int n, float want, int weight);
/* the first n characters' width, in the atlas's pixels */
float tx_width(const tx_atlas *a, const char *s, int n);
/* paints text into an image, its middle at (x, y), size pixels high */
void tx_paint(pn_image *im, const char *s, float x, float y, float size, int weight, unsigned rgb, float alpha);
void tx_paint_right(pn_image *im, const char *s, float x, float y, float size, int weight, unsigned rgb, float alpha);
/* every atlas forgotten (their textures too) */
void tx_reset(void);
/* on: the atlases come from the bitmap face in testfont.c, the same on every platform (for the pixel references) */
void tx_test_font(int on);

/* bytes of glyph atlas textures held */
long tx_bytes(void);
/* the graphics detail (0 low, 1 high, as in gfx.h): at low, fewer sizes of atlas are made, and the text of other sizes is scaled. With large textures at high the
 * atlases keep 8 bits of coverage and not 4. */
void tx_set_detail(int level, int large);
/* the card's largest texture: no atlas is made wider or taller. This is a limit of the card and not a quality step. */
void tx_set_max(int n);
int tx_count(void);                     /* how many atlases, and the largest one's size */
void tx_largest(int *w, int *h);

#endif
