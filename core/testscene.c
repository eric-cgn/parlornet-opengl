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
    static const char *LINES[] = {"P 1 0 0 0 0 0 7 0 3 0 0 0 0 3 0 0 0 0 0 -14 0 0 0 0 2", "B 1 0", "O 1 1", "DR 5 2", "D 5",
                                  "C 2 1", "W 0", "Q move", "M 13-8"};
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
    ui_end();
    gx_end();
}
