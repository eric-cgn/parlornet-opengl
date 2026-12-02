/* Tests of the widgets (ui.c): a click activates a button on the next frame, Tab moves the focus and Enter presses
 * the focused button, a modal takes the input from what is under it and Escape closes it, a field takes the
 * platform's text and says when Enter was pressed in it. */
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/gfx.h"
#include "../core/ui.h"
#include "null_gl.h"
#include "null_platform.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static int a, b, entered, modal, closed;
static ui_field_t f;

static void frame(void) {
    gx_begin(UI_BG);
    ui_begin();
    a = ui_button(1, 10, 10, 100, 40, "Roll", UI_PRIMARY, 1);
    b = ui_button(2, 120, 10, 100, 40, "Double", UI_PLAIN, 1);
    entered = ui_field(3, 10, 60, 200, 40, &f, "Name", "Name");
    if (modal) {
        ui_rect in = ui_modal_begin(4, 300, 200, "Sure?", &closed);
        ui_button(5, in.x, in.y, 80, 40, "Yes", UI_PRIMARY, 1);
        ui_modal_end();
    }
    ui_end();
    gx_end();
}

/* a page 300 high in a box 100 high at (400, 100), and a slider */
static float page_h = 300;
static int slider_value = 5;
static void scroll_frame(void) {
    gx_begin(UI_BG);
    ui_begin();
    ui_scroll_begin(9, 400, 100, 200, 100, page_h);
    ui_scroll_end();
    ui_slider(10, 10, 300, 200, 40, "Power", &slider_value, 0, 10);
    ui_end();
    gx_end();
}
/* a link and a check box, with plain space around them */
static void press_frame(void) {
    gx_begin(UI_BG);
    ui_begin();
    ui_link(11, 10, 500, "Terms and privacy", 14);
    ui_check(12, 10, 540, 200, "Stay signed in", 0);
    ui_end();
    gx_end();
}
static float scrolled(void) {
    float y;
    ui_scroll_info(9, &y, 0, 0);
    return y;
}

/* what a pointer with no wheel (PF_SCROLL_BY_HAND) can do to a scroll area, and what a platform without the feature cannot */
static void test_scroll_by_hand(void) {
    int feats = np_feats;
    scroll_frame();
    np_feats = 0;
    ui_pointer(PN_MOVE, 450, 150, 1, 0, 0);
    CHECK(ui_key(PN_K_DOWN, 0, 0) == 0 && scrolled() == 0);
    ui_pointer(PN_DOWN, 450, 150, 1, 0, 0); ui_pointer(PN_MOVE, 450, 110, 1, 0, 0); ui_pointer(PN_UP, 450, 110, 1, 0, 0);
    scroll_frame();
    CHECK(scrolled() == 0);
    np_feats = PF_SCROLL_BY_HAND;
    /* the keys move the area under the pointer */
    ui_pointer(PN_MOVE, 450, 150, 1, 0, 0);
    CHECK(ui_key(PN_K_DOWN, 0, 0) == 1 && scrolled() == 40);
    CHECK(ui_key(PN_K_UP, 0, 0) == 1 && scrolled() == 0);
    CHECK(ui_key(PN_K_PGDN, 0, 0) == 1 && scrolled() == 60);
    CHECK(ui_key(PN_K_END, 0, 0) == 1 && scrolled() == 200);
    CHECK(ui_key(PN_K_HOME, 0, 0) == 1 && scrolled() == 0);
    CHECK(ui_key(PN_K_DOWN, PN_CMD, 0) == 0 && ui_key(PN_K_DOWN, 0, 1) == 0 && scrolled() == 0);
    /* with the pointer elsewhere there is nothing to scroll */
    ui_pointer(PN_MOVE, 50, 450, 1, 0, 0);
    CHECK(ui_key(PN_K_DOWN, 0, 0) == 0 && scrolled() == 0);
    /* a press in the area and a drag up moves the page up, and the release after the drag is no click */
    ui_pointer(PN_DOWN, 450, 180, 1, 0, 0);
    ui_pointer(PN_MOVE, 450, 150, 1, 0, 0);
    CHECK(scrolled() == 30);
    ui_pointer(PN_MOVE, 450, 160, 1, 0, 0);
    CHECK(scrolled() == 20);
    ui_pointer(PN_UP, 450, 160, 1, 0, 0);
    /* a small movement is not a drag */
    ui_pointer(PN_DOWN, 450, 150, 1, 0, 0); ui_pointer(PN_MOVE, 450, 145, 1, 0, 0); ui_pointer(PN_UP, 450, 145, 1, 0, 0);
    CHECK(scrolled() == 20);
    np_feats = feats;
}

/* the pointer's shape: the pointing hand over what is pressed, the arrow over plain space, the I-beam over a text field,
 * the open hand over a slider, a scroll bar and, on a platform with no wheel, a scroll area, and the closed hand while
 * one of them is dragged */
static void test_cursor_and_bar(void) {
    int feats = np_feats;
    float y;
    np_feats = 0;
    page_h = 300;
    scroll_frame();
    frame();
    ui_pointer(PN_MOVE, 50, 30, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_POINTER);
    ui_pointer(PN_MOVE, 160, 30, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_POINTER);
    ui_pointer(PN_MOVE, 50, 80, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_TEXT);
    ui_pointer(PN_MOVE, 300, 30, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_DEFAULT);
    /* a link and a check box press as buttons do */
    press_frame();
    ui_pointer(PN_MOVE, 40, 500, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_POINTER);
    ui_pointer(PN_MOVE, 40, 558, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_POINTER);
    ui_pointer(PN_MOVE, 40, 520, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_DEFAULT);
    scroll_frame();
    /* a slider: the open hand, the closed hand while it is dragged, the open hand again after */
    ui_pointer(PN_MOVE, 100, 320, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRAB);
    ui_pointer(PN_DOWN, 100, 320, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRABBING);
    ui_pointer(PN_MOVE, 150, 320, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRABBING && slider_value > 5);
    ui_pointer(PN_UP, 150, 320, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRAB);
    /* a scroll area with a wheel is the arrow, and with no wheel the open hand, since it can then be dragged */
    ui_pointer(PN_MOVE, 450, 150, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_DEFAULT);
    np_feats = PF_SCROLL_BY_HAND;
    ui_pointer(PN_MOVE, 451, 150, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRAB);
    ui_pointer(PN_DOWN, 450, 180, 1, 0, 0);
    ui_pointer(PN_MOVE, 450, 150, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRABBING);
    ui_pointer(PN_UP, 450, 150, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRAB);
    ui_pointer(PN_MOVE, 50, 450, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_DEFAULT);
    /* the scroll bar: the thumb at the right edge of an area that overflows is the open hand, and dragging it scrolls the page */
    np_feats = 0;
    ui_scroll_to(9, 0);
    scroll_frame();
    ui_pointer(PN_MOVE, 595, 110, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_GRAB);
    ui_pointer(PN_DOWN, 595, 110, 1, 0, 0);
    ui_pointer(PN_MOVE, 595, 140, 1, 0, 0);
    ui_scroll_info(9, &y, 0, 0);
    CHECK(np_cursor == PF_CUR_GRABBING && y > 90 && y < 100);
    ui_pointer(PN_MOVE, 595, 400, 1, 0, 0);
    ui_scroll_info(9, &y, 0, 0);
    CHECK(y == 200);
    ui_pointer(PN_UP, 595, 400, 1, 0, 0);
    scroll_frame();
    /* a press on the strip beside the thumb brings the thumb there */
    ui_scroll_to(9, 0);
    scroll_frame();
    ui_pointer(PN_DOWN, 595, 160, 1, 0, 0);
    ui_pointer(PN_UP, 595, 160, 1, 0, 0);
    ui_scroll_info(9, &y, 0, 0);
    CHECK(y > 100 && y < 160);
    /* an area whose contents fit has no bar: nothing to take hold of */
    page_h = 80;
    ui_scroll_to(9, 0);
    scroll_frame();
    ui_pointer(PN_MOVE, 595, 110, 1, 0, 0);
    CHECK(np_cursor == PF_CUR_DEFAULT);
    ui_pointer(PN_DOWN, 595, 110, 1, 0, 0); ui_pointer(PN_MOVE, 595, 150, 1, 0, 0); ui_pointer(PN_UP, 595, 150, 1, 0, 0);
    ui_scroll_info(9, &y, 0, 0);
    CHECK(y == 0);
    page_h = 300;
    ui_scroll_to(9, 0);
    scroll_frame();
    ui_pointer(PN_MOVE, 50, 450, 1, 0, 0);
    ui_focus(0);
    np_feats = feats;
}

/* Text at each graphics detail: the strings' widths are all kinds of numbers, and every upload carries rows that are whole units of 4 bytes, so a
 * card left at GL's default row alignment reads them right. At Low a string is a part of a sheet of coverage 1 byte a texel, which is where a row
 * of an odd width would go wrong. A string is uploaded once. */
static void test_text_rows(void) {
    static const char *words[] = {"a", "ab", "abc", "Roll", "Double", "Resign", "Your move", "x", "Waiting for the other player", "7", "Hello there", "ParlorNet Play"};
    static const int details[3] = {GX_LOW, GX_HIGH, GX_EXTREME};
    int d, k, f, i;
    np_w = 640; np_h = 480; np_scale = 1;
    for (d = 0; d < 3; d++) {
        int again = 0, sheets = 0;
        gx_set_detail(details[d] == GX_LOW ? GX_HIGH : GX_LOW);     /* a change forgets every texture */
        gx_begin(0); gx_end();
        gx_set_detail(details[d]);
        gl_up_clear();
        for (f = 0; f < 3; f++) {
            int before = gl_up_total;
            gx_begin(UI_BG);
            for (k = 0; k < (int)(sizeof words / sizeof words[0]); k++) {
                gx_text(words[k], 20, 20 + k * 24, 15, 400, 0xffffff, 1, GX_LEFT);
                gx_text(words[k], 300, 20 + k * 24, 22, 700, 0xffffff, 1, GX_CENTER);
            }
            gx_end();
            if (f > 0) again += gl_up_total - before;
        }
        for (i = 0; i < gl_nup; i++) if (gl_up[i].bpp == 1) { sheets++; CHECK(gl_up[i].w % 4 == 0); }
        CHECK(gl_up_total > 0 && again == 0 && gl_misaligned == 0);
        CHECK(details[d] != GX_LOW || sheets > 0);      /* at Low the strings go into a sheet by their own sizes */
    }
    CHECK(gl_errors == 0);
}

int main(void) {
    test_cursor_and_bar();
    test_text_rows();
    test_scroll_by_hand();
    frame();
    ui_pointer(PN_DOWN, 50, 30, 1, 0, 0); ui_pointer(PN_UP, 50, 30, 1, 0, 0);
    frame();
    CHECK(a == 1 && b == 0);
    frame();
    CHECK(a == 0);
    /* a press that ends elsewhere is no click */
    ui_pointer(PN_DOWN, 50, 30, 1, 0, 0); ui_pointer(PN_UP, 150, 30, 1, 0, 0);
    frame();
    CHECK(a == 0 && b == 0);
    /* Tab, Tab: the second button; Enter presses it */
    ui_key(PN_K_TAB, 0, 0); ui_key(PN_K_TAB, 0, 0);
    CHECK(ui_focused() == 2 && strcmp(np_said, "Double") == 0);
    ui_key(PN_K_ENTER, 0, 0);
    frame();
    CHECK(b == 1);
    /* Tab to the field; the platform's text comes in; Enter in it */
    ui_key(PN_K_TAB, 0, 0);
    CHECK(ui_focused() == 3);
    ui_text_input("ann", 3);
    CHECK(strcmp(f.text, "ann") == 0 && f.caret == 3);
    ui_key(PN_K_ENTER, 0, 1);
    frame();
    CHECK(entered == 1);
    /* without a native text input (no PF_TEXT) the core edits the field by the keys it is given */
    {
        int feats = np_feats;
        np_feats = 0;
        ui_field_set(&f, "");
        ui_pointer(PN_DOWN, 50, 80, 1, 0, 0); ui_pointer(PN_UP, 50, 80, 1, 0, 0);
        frame();
        CHECK(ui_typing());
        ui_key('a', 0, 0); ui_key('b', 0, 0); ui_key('c', 0, 0);
        ui_key(PN_K_LEFT, 0, 0); ui_key(PN_K_BACK, 0, 0);
        CHECK(strcmp(f.text, "ac") == 0 && f.caret == 1);
        ui_key(PN_K_END, 0, 0); ui_key('!', 0, 0);
        CHECK(strcmp(f.text, "ac!") == 0);
        entered = 0;
        ui_key(PN_K_ENTER, 0, 0);
        frame();
        CHECK(entered == 1);
        /* with PF_TEXT the platform's input takes the keys, and the core does not */
        np_feats = PF_TEXT;
        CHECK(ui_key('z', 0, 0) == 0 && strcmp(f.text, "ac!") == 0);
        np_feats = feats;
    }
    /* a modal: what is under it takes no clicks; Escape closes it */
    modal = 1;
    frame();
    ui_pointer(PN_DOWN, 50, 30, 1, 0, 0); ui_pointer(PN_UP, 50, 30, 1, 0, 0);
    frame();
    CHECK(a == 0);
    CHECK(ui_key(PN_K_ESC, 0, 0) == 1);
    frame();
    CHECK(closed == 1);
    CHECK(gl_errors == 0);
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("test_ui: ok\n");
    return 0;
}
