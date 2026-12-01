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

/* a page 300 high in a box 100 high at (400, 100) */
static void scroll_frame(void) {
    gx_begin(UI_BG);
    ui_begin();
    ui_scroll_begin(9, 400, 100, 200, 100, 300);
    ui_scroll_end();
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

int main(void) {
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
