/* Mac OS 9 platform: the pointer's shapes. The arrow, the I-beam and the crosshair are the system's. The pointing
 * hand, the open hand and the closed hand are drawn here, 16 by 16: # is black, . is white and a blank is clear. */
#include <Multiverse.h>
#include <string.h>
#include "../core/platform.h"
#include "mac.h"

static const char *const POINTER_ART[16] = {
    "     ##",
    "    #..#",
    "    #..#",
    "    #..#",
    "    #..###",
    "    #..#..##",
    " ## #..#..#.#",
    "#..##........#",
    "#...#........#",
    " #............#",
    " #...........#",
    "  #..........#",
    "  #.........#",
    "   #........#",
    "   #.......#",
    "   #########"
};
static const char *const OPEN_ART[16] = {
    "      ##  ##",
    "  ##  #..##..#",
    " #..##..#..#..#",
    " #..#.....#...#",
    "  #..#..#..#..#",
    "   #..#..#..#..#",
    " ## #........#.#",
    "#..##.........#",
    "#.............#",
    " #............#",
    "  #...........#",
    "  #..........#",
    "   #.........#",
    "    #.......#",
    "    #.......#",
    "    #########"
};
static const char *const CLOSED_ART[16] = {
    "",
    "",
    "",
    "      ## ## ##",
    "    ##..#..#..#",
    "   #..#..#..#..#",
    "   #............#",
    "   #............#",
    "    #...........#",
    "    #..........#",
    "     #.........#",
    "     #........#",
    "      #.......#",
    "      #########",
    "",
    ""
};

static Cursor hand, open_hand, closed_hand;
static int shape = -1;

static void from_art(Cursor *c, const char *const art[16], int hx, int hy) {
    int y, x;
    memset(c, 0, sizeof *c);
    for (y = 0; y < 16; y++) {
        unsigned short d = 0, m = 0;
        for (x = 0; x < 16 && art[y][x]; x++) {
            char ch = art[y][x];
            if (ch == '#') { d |= (unsigned short)(0x8000 >> x); m |= (unsigned short)(0x8000 >> x); }
            else if (ch == '.') m |= (unsigned short)(0x8000 >> x);
        }
        c->data[y] = d;
        c->mask[y] = m;
    }
    c->hotSpot.h = hx;
    c->hotSpot.v = hy;
}

void pm_cursor_start(void) {
    from_art(&hand, POINTER_ART, 5, 0);
    from_art(&open_hand, OPEN_ART, 8, 8);
    from_art(&closed_hand, CLOSED_ART, 8, 8);
    shape = -1;
}

void pm_cursor_set(int s) {
    CursHandle c;
    if (s == shape) return;
    shape = s;
    switch (s) {
    case PF_CUR_POINTER: SetCursor(&hand); break;
    case PF_CUR_GRAB: SetCursor(&open_hand); break;
    case PF_CUR_GRABBING: SetCursor(&closed_hand); break;
    case PF_CUR_AIM: c = GetCursor(crossCursor); if (c) SetCursor(*c); else InitCursor(); break;
    case PF_CUR_TEXT: c = GetCursor(iBeamCursor); if (c) SetCursor(*c); else InitCursor(); break;
    default: InitCursor(); break;
    }
}
