/* ParlorNet Play's core: fixed scenes for the pixel references. pn_test_scene(n) makes pn_frame() draw scene n with
 * the bitmap face instead of the program's screens, so each platform's drawing can be checked against the same
 * reference images. 0 goes back to the program. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "testscene.h"
#include "game.h"

int pn_test;

void pn_test_scene(int n) {
    pn_test = n;
    tx_test_font(n != 0);
    pf_redraw();
}

static void widgets(void) {
    float s = ui_scale();
    static ui_field_t f;
    int closed = 0;
    ui_rect in;
    if (!f.text[0]) ui_field_set(&f, "Grid Words");
    gx_text("Widgets", 24 * s, 30 * s, 22, 600, UI_HEAD, 1, GX_LEFT);
    ui_button(ui_id("t", 1), 24, 60, 140, 44, "Roll", UI_PRIMARY, 1);
    ui_button(ui_id("t", 2), 176, 60, 140, 44, "Double to 2", UI_PLAIN, 1);
    ui_button(ui_id("t", 3), 328, 60, 110, 44, "Resign", UI_DANGER_B, 1);
    ui_button(ui_id("t", 4), 450, 60, 140, 44, "Confirm move", UI_PRIMARY, 0);
    ui_button(ui_id("t", 5), 24, 116, 140, 40, "by color", UI_ON, 1);
    ui_check(ui_id("t", 6), 176, 118, 200, "Play the bot", 1);
    ui_field(ui_id("t", 7), 24, 170, 300, 42, &f, "Name", "Game");
    ui_para("The quick brown fox jumps over the lazy dog, 0123456789 times, with a checker on 24.", 24, 226, 280, 15, 400, UI_INK, 1);
    ui_icon_button(ui_id("t", 8), 540, 120, 40, GX_I_CHAT, "Table talk", 3);
    in = ui_modal_begin(ui_id("t", 9), 300, 180, "A modal", &closed);
    ui_para("Its words wrap inside the card.", in.x, in.y, in.w, 15, 400, UI_INK, 1);
    ui_button(ui_id("t", 10), in.x, in.y + 40, 120, 40, "Yes", UI_PRIMARY, 1);
    ui_modal_end();
}

/* A real position, drawn by the game's own code: a point closed up to seven checkers, a column of fourteen that
 * shows thirteen and its count, a checker on the bar, one borne off on each side, the 2 of a 5 and 2 used, and the
 * cube at 2 on its owner's side. */
static void board(float w, float h) {
    static gx_item items[600];
    static const char *LINES[] = {"P\t1\t0\t0\t0\t0\t0\t7\t0\t3\t0\t0\t0\t0\t3\t0\t0\t0\t0\t0\t-14\t0\t0\t0\t0\t2", "B\t1\t0", "O\t1\t1", "DR\t5\t2", "D\t5",
                                  "C\t2\t1", "W\t0", "Q\tmove", "M\t13-8"};
    g_scene sc;
    memset(&sc, 0, sizeof sc);
    sc.items = items; sc.max = 600;
    g_backgammon.open();
    g_backgammon.view(9, LINES);
    g_backgammon.frame(0, &sc);
    gx_scene(0, 0, w, h, &sc.view, sc.items, sc.n, sc.bg);
    gx_text("Backgammon", 16, 20, 16, 600, UI_INK, 1, GX_LEFT);
}

void test_scene_draw(int n) {
    gx_begin(UI_BG);
    ui_begin();
    if (n == 1) widgets();
    else if (n == 2) board(gx_w(), gx_h());
    else if (n >= 3 && n <= 5) {
        /* the same widgets with a square that is somewhere else in each scene */
        widgets();
        gx_fill((60 + 40 * (n - 3)) * ui_scale(), 300 * ui_scale(), 30 * ui_scale(), 30 * ui_scale(), 0xd04030, 1, 4);
    }
    else if (n >= 6 && n <= 8) {
        /* a table with a still piece and a piece that is somewhere else in each scene */
        static gx_item items[3];
        gx_view v;
        memset(items, 0, sizeof items);
        memset(&v, 0, sizeof v);
        v.w = 10; v.h = 6; v.tilt = 30;
        items[0].t = GX_BOX; items[0].x = 5; items[0].y = 3; items[0].w = 10; items[0].h = 6; items[0].d = 0.3f; items[0].a = 0x2a6a3a;
        items[1].t = GX_DISC; items[1].x = 2; items[1].y = 3; items[1].r = 0.5f; items[1].h = 0.3f; items[1].a = 0xe0e0e0;
        items[2].t = GX_DISC; items[2].x = 3.0f + 2.0f * (n - 5); items[2].y = 4; items[2].r = 0.5f; items[2].h = 0.3f; items[2].a = 0xd04030;
        gx_scene(0, 0, gx_w(), gx_h(), &v, items, 3, UI_BG);
    }
    ui_end();
    gx_end();
}
