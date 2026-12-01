/* Mac OS 9 platform: the pointer's shapes, as pictures of 1 pixel squares. The program hides the system's pointer over
 * its window and draws its own into the frame, so each shape the core asks for with pf_cursor is here. # is black, .
 * is white and a blank is clear. The functions turn a shape into runs of one color along a row, which the drawing
 * makes into rectangles. This file needs no Toolbox, so the tests build it. */
#include <string.h>
#include "../core/platform.h"
#include "logic.h"

#define ART_ROWS 20

typedef struct { const char *rows[ART_ROWS]; int hx, hy; } art;

/* The arrow is the classic one, black with a white edge, from the system's own picture. */
static const art ARROW = {{
    "..",
    ".#.",
    ".##.",
    ".###.",
    ".####.",
    ".#####.",
    ".######.",
    ".#######.",
    ".########.",
    ".#####.....",
    ".##.##.",
    ".#. .##.",
    "..  .##.",
    ".    .##.",
    "     .##.",
    "      ..."
}, 1, 1};

/* The hands are white with a black edge, as the classic ones are. Each finger is two pixels wide, with a black line between
 * it and the next. The pointing hand has its first finger up and the others folded. */
static const art HAND = {{
    "    ##",
    "   #..#",
    "   #..#",
    "   #..#",
    "   #..#",
    "   #..###",
    "   #..#..###",
    "   #..#..#..###",
    " ###..#..#..#..#",
    "#..#...........#",
    "#...#..........#",
    " #.............#",
    "  #............#",
    "  #...........#",
    "   #..........#",
    "    #........#",
    "    ##########"
}, 4, 0};

/* The open hand: four fingers up, the middle one longest, and the thumb out to the side. */
static const art OPEN = {{
    "       ##",
    "    ###..###",
    "   #..#..#..#",
    "   #..#..#..###",
    "   #..#..#..#..#",
    "   #..#..#..#..#",
    " ###..#..#..#..#",
    "#..#..#..#..#..#",
    "#..#...........#",
    "#...#..........#",
    " #.............#",
    "  #............#",
    "  #...........#",
    "   #..........#",
    "    #........#",
    "    ##########"
}, 8, 8};

/* The closed hand: the same hand as a fist, with the knuckles on top. Its hot spot is as far above the wrist as the open hand's,
 * so that the hand does not jump when it closes. */
static const art CLOSED = {{
    "    ## ## ##",
    "   #..#..#..###",
    "   #..#..#..#..#",
    " ###...........#",
    "#..#...........#",
    "#...#..........#",
    " #.............#",
    "  #............#",
    "  #...........#",
    "   #..........#",
    "    #........#",
    "    ##########"
}, 8, 4};

/* The I-beam is the classic one, black, with a white edge so that it shows on a dark background. */
static const art IBEAM = {{
    ".... ....",
    ".##...##.",
    "...#.#...",
    "  ..#..",
    "   .#.",
    "   .#.",
    "   .#.",
    "   .#.",
    "   .#.",
    "   .#.",
    "   .#.",
    "   .#.",
    "   .#.",
    "  ..#..",
    "...#.#...",
    ".##...##.",
    ".... ...."
}, 4, 8};

/* the crosshair is made once: a black line a pixel wide, with a white pixel on each side, and a gap in the middle */
static art cross;
static char cross_rows[15][16];
static int cross_made;

static const art *crosshair(void) {
    if (!cross_made) {
        int x, y;
        for (y = 0; y < 15; y++) {
            for (x = 0; x < 15; x++) {
                int dx = x - 7, dy = y - 7, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
                char c = ' ';
                if (ax >= 2 && ay == 0) c = '#';
                else if (ay >= 2 && ax == 0) c = '#';
                else if (ax >= 2 && ay == 1) c = '.';
                else if (ay >= 2 && ax == 1) c = '.';
                cross_rows[y][x] = c;
            }
            cross_rows[y][15] = 0;
            cross.rows[y] = cross_rows[y];
        }
        cross.hx = 7;
        cross.hy = 7;
        cross_made = 1;
    }
    return &cross;
}

static const art *art_of(int shape) {
    switch (shape) {
    case PF_CUR_POINTER: return &HAND;
    case PF_CUR_GRAB: return &OPEN;
    case PF_CUR_GRABBING: return &CLOSED;
    case PF_CUR_AIM: return crosshair();
    case PF_CUR_TEXT: return &IBEAM;
    default: return &ARROW;
    }
}

int pm_shape_runs(int shape, pm_run *out, int max, int *hot_x, int *hot_y) {
    const art *a = art_of(shape);
    int y, n = 0;
    *hot_x = a->hx;
    *hot_y = a->hy;
    for (y = 0; y < ART_ROWS && a->rows[y]; y++) {
        const char *row = a->rows[y];
        int x = 0, len = (int)strlen(row);
        while (x < len) {
            char c = row[x];
            int start = x;
            if (c != '#' && c != '.') { x++; continue; }
            while (x < len && row[x] == c) x++;
            if (n < max) {
                out[n].x = (short)start;
                out[n].y = (short)y;
                out[n].w = (short)(x - start);
                out[n].white = c == '.';
                n++;
            }
        }
    }
    return n;
}

int pm_shape_cursor(int shape, unsigned short data[16], unsigned short mask[16], int *hot_x, int *hot_y) {
    const art *a = art_of(shape);
    int y, x;
    for (y = 0; y < 16; y++) data[y] = mask[y] = 0;
    *hot_x = a->hx;
    *hot_y = a->hy;
    for (y = 0; y < ART_ROWS && a->rows[y]; y++) {
        const char *row = a->rows[y];
        if (y >= 16) return 0;
        for (x = 0; row[x]; x++) {
            if (row[x] == ' ') continue;
            if (x >= 16) return 0;
            mask[y] |= (unsigned short)(0x8000u >> x);
            if (row[x] == '#') data[y] |= (unsigned short)(0x8000u >> x);
        }
    }
    return 1;
}

/* the Appearance Manager's numbers (Appearance.h) */
long pm_theme_cursor(int shape) {
    switch (shape) {
    case PF_CUR_TEXT: return 4;          /* kThemeIBeamCursor */
    case PF_CUR_AIM: return 5;           /* kThemeCrossCursor */
    case PF_CUR_GRABBING: return 8;      /* kThemeClosedHandCursor */
    case PF_CUR_GRAB: return 9;          /* kThemeOpenHandCursor */
    case PF_CUR_POINTER: return 10;      /* kThemePointingHandCursor */
    default: return 0;                   /* kThemeArrowCursor */
    }
}

int pm_classic_cursor(int shape) {
    switch (shape) {
    case PF_CUR_TEXT: return 1;          /* iBeamCursor */
    case PF_CUR_AIM: return 2;           /* crossCursor */
    case PF_CUR_DEFAULT: return 0;       /* the arrow, qd.arrow */
    default: return -1;
    }
}

/* The system's pointer is hidden, and ours is drawn, only while the pointer is over the window's contents, the program
 * is in front and its window is the active one. In any other case, such as over a menu, beyond the window's edge, in a
 * dialog or after the program was put in the background, the system's pointer is the one to see. */
int pm_own_pointer(int in_front, int window_active, int inside) {
    return in_front && window_active && inside;
}
