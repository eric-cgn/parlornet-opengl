/* Tests of the widgets (ui.c): a click activates a button on the next frame, Tab moves the focus and Enter presses
 * the focused button, a modal takes the input from what is under it and Escape closes it, a field takes the
 * platform's text and says when Enter was pressed in it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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

/* the clock moves and frames are drawn until nothing moves, which the eased steps of the keys and the wheel take well under a second to do */
static float settled(void) {
    int i;
    for (i = 0; i < 120 && ui_scroll_moving(); i++) { np_now += 16.7; scroll_frame(); }
    return scrolled();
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
    CHECK(ui_key(PN_K_DOWN, 0, 0) == 1 && settled() == 40);
    CHECK(ui_key(PN_K_UP, 0, 0) == 1 && settled() == 0);
    CHECK(ui_key(PN_K_PGDN, 0, 0) == 1 && settled() == 60);
    CHECK(ui_key(PN_K_END, 0, 0) == 1 && settled() == 200);
    CHECK(ui_key(PN_K_HOME, 0, 0) == 1 && settled() == 0);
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
    static const int details[3] = {GX_LOW, GX_HIGH, GX_HIGH};     /* the third is High with large textures */
    int d, k, f, i;
    np_w = 640; np_h = 480; np_scale = 1;
    for (d = 0; d < 3; d++) {
        int again = 0, sheets = 0;
        gx_set_large(0);
        gx_set_detail(details[d] == GX_LOW ? GX_HIGH : GX_LOW);     /* a change forgets every texture */
        gx_begin(0); gx_end();
        gx_set_detail(details[d]);
        gx_set_large(d == 2);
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


/* ---- the scroll areas' motion --------------------------------------------------------------------------------------- */
#define RATE 3.07
static int trace_on;
static void run_ms(double ms, double step) {
    double t;
    for (t = 0; t + step <= ms + 0.001; t += step) { np_now += step; scroll_frame(); }
}
/* a drag of 10 steps of 5 points, 10 ms apart, up the page: the content goes 500 points a second */
static void drag_up(int rest_ms) {
    int i;
    ui_pointer(PN_DOWN, 450, 190, 1, 1, 0);
    for (i = 1; i <= 10; i++) { np_now += 10; ui_pointer(PN_MOVE, 450, 190 - 5 * i, 1, 1, 0); }
    np_now += rest_ms;
    ui_pointer(PN_UP, 450, 140, 1, 1, 0);
}
/* the fling after such a drag, drawn at one frame every step ms for up to ten seconds: where it comes to rest */
static float fling_end(double step, int check_curve) {
    double t0, t = 0;
    float y;
    int i;
    ui_scroll_to(9, 0);
    scroll_frame();
    drag_up(0);
    y = scrolled();
    CHECK(y == 50);
    t0 = np_now;
    CHECK(ui_scroll_moving());
    for (i = 0; i < 400 && ui_scroll_moving(); i++) {
        double want;
        np_now += step; scroll_frame();
        t = (np_now - t0) / 1000.0;
        want = 50 + 500 * (1 - exp(-RATE * t)) / RATE;
        if (trace_on) printf("trace %4.0f ms %8.2f points %8.2f points a second\n", t * 1000, scrolled(), 500 * exp(-RATE * t));
        if (check_curve) CHECK(fabs(scrolled() - want) < 0.6 || !ui_scroll_moving());
    }
    CHECK(!ui_scroll_moving());
    return scrolled();
}

static void test_fling(void) {
    int feats = np_feats, before, i;
    float y, y60, y2;
    double t;
    np_feats = 0;
    page_h = 20000;
    np_now = 1000;
    trace_on = getenv("PN_TRACE") != 0;
    ui_scroll_to(9, 0);
    scroll_frame();
    /* while the finger drags, the content follows it exactly */
    ui_pointer(PN_DOWN, 450, 190, 1, 1, 0);
    np_now += 10; ui_pointer(PN_MOVE, 450, 150, 1, 1, 0);
    CHECK(scrolled() == 40);
    np_now += 10; ui_pointer(PN_MOVE, 450, 170, 1, 1, 0);
    CHECK(scrolled() == 20);
    ui_pointer(PN_CANCEL, 450, 170, 1, 1, 0);
    run_ms(500, 16.7);
    CHECK(!ui_scroll_moving() && scrolled() == 20);              /* a cancelled touch does not fling */
    /* on release the content goes on with the speed it had, slows down by the friction's curve and stops by itself */
    y60 = fling_end(1000.0 / 60, 1);
    CHECK(fabs(y60 - (50 + 500 / RATE)) < 1.0);
    /* no frames are asked for once it is still */
    before = np_redraws;
    run_ms(200, 16.7);
    CHECK(np_redraws == before && !ui_scroll_moving());
    /* while it moves, each frame asks for the next */
    ui_scroll_to(9, 0);
    scroll_frame();
    drag_up(0);
    before = np_redraws;
    run_ms(33.4, 16.7);
    CHECK(np_redraws >= before + 2 && ui_scroll_moving());
    ui_pointer(PN_DOWN, 450, 150, 1, 1, 0); ui_pointer(PN_UP, 450, 150, 1, 1, 0);
    run_ms(100, 16.7);
    /* the speed does not depend on the frame rate: at two frames a second, the fling ends where it ends at sixty */
    y2 = fling_end(500, 0);
    CHECK(fabs(y2 - y60) <= 1.0);
    y2 = fling_end(250, 0);
    CHECK(fabs(y2 - y60) <= 1.0);
    y2 = fling_end(1000.0 / 144, 0);
    CHECK(fabs(y2 - y60) <= 1.0);
    /* a finger that rested before it let go leaves the content where it is */
    ui_scroll_to(9, 0);
    scroll_frame();
    drag_up(200);
    CHECK(!ui_scroll_moving() && scrolled() == 50);
    /* a touch on moving content stops it, at once, and is no click */
    ui_scroll_to(9, 0);
    scroll_frame();
    drag_up(0);
    run_ms(300, 16.7);
    CHECK(ui_scroll_moving());
    y = scrolled();
    ui_pointer(PN_DOWN, 450, 150, 1, 1, 0);
    run_ms(16.7, 16.7);
    CHECK(!ui_scroll_moving());
    y2 = scrolled();
    CHECK(fabs(y2 - y) < 20);
    run_ms(500, 16.7);
    CHECK(scrolled() == y2);
    ui_pointer(PN_UP, 450, 150, 1, 1, 0);
    CHECK(!ui_scroll_moving() && scrolled() == y2);
    /* the end of the page stops it: down to the foot and up to the head */
    page_h = 300;
    ui_scroll_to(9, 0);
    scroll_frame();
    drag_up(0);
    run_ms(1500, 16.7);
    CHECK(scrolled() == 200 && !ui_scroll_moving());
    ui_pointer(PN_DOWN, 450, 140, 1, 1, 0);
    for (i = 1; i <= 10; i++) { np_now += 10; ui_pointer(PN_MOVE, 450, 140 + 5 * i, 1, 1, 0); }
    ui_pointer(PN_UP, 450, 190, 1, 1, 0);
    run_ms(2500, 16.7);
    CHECK(scrolled() == 0 && !ui_scroll_moving());
    /* a mouse drags and flings where the platform has no wheel, and does not where it has one */
    np_feats = PF_SCROLL_BY_HAND;
    page_h = 20000;
    ui_scroll_to(9, 0);
    scroll_frame();
    ui_pointer(PN_DOWN, 450, 190, 1, 0, 0);
    for (i = 1; i <= 10; i++) { np_now += 10; ui_pointer(PN_MOVE, 450, 190 - 5 * i, 1, 0, 0); }
    ui_pointer(PN_UP, 450, 140, 1, 0, 0);
    CHECK(scrolled() == 50 && ui_scroll_moving());
    run_ms(4000, 16.7);
    CHECK(!ui_scroll_moving() && fabs(scrolled() - y60) < 1.0);
    np_feats = 0;
    /* the wheel in steps eases and adds up, one that sends exact distances moves the area as it comes */
    page_h = 20000;
    ui_scroll_to(9, 0);
    scroll_frame();
    CHECK(ui_wheel(450, 150, 0, 100) && scrolled() == 0);
    run_ms(16.7, 16.7);
    y = scrolled();
    CHECK(y > 0 && y < 50 && ui_scroll_moving());
    ui_wheel(450, 150, 0, 100);
    CHECK(settled() == 200);
    CHECK(ui_wheel(450, 150, 0, -10) && scrolled() == 190);
    ui_wheel(450, 150, 0, 7);
    CHECK(scrolled() == 197 && !ui_scroll_moving());
    ui_wheel(450, 150, 0, -100);
    run_ms(500, 500);
    CHECK(scrolled() == 97 && !ui_scroll_moving());             /* even at two frames a second it does not overshoot */
    for (t = 0; t < 3; t++) ui_wheel(450, 150, 0, -100);
    CHECK(settled() == 0);
    /* a wheel step stops a fling */
    ui_scroll_to(9, 0);
    scroll_frame();
    drag_up(0);
    run_ms(100, 16.7);
    ui_wheel(450, 150, 0, 100);
    y = scrolled();
    run_ms(16.7, 16.7);
    CHECK(scrolled() > y);
    y2 = settled();
    CHECK(fabs(y2 - (y + 100)) < 1.0 && !ui_scroll_moving());
    page_h = 300;
    ui_scroll_to(9, 0);
    scroll_frame();
    np_feats = feats;
}

/* a slider and a board inside a scroll area: dragging them moves them, and never starts a fling of the area */
static float inner_h = 1000;
static int inner_value = 5, inner_board;
static void inner_fn(int kind, float x, float y, int id, int touch, int mods) { (void)x; (void)y; (void)id; (void)touch; (void)mods; if (kind == PN_DOWN) inner_board = 1; }
static void inner_frame(void) {
    gx_begin(UI_BG);
    ui_begin();
    ui_scroll_begin(30, 10, 360, 300, 120, inner_h);
    ui_slider(31, 20, 380, 200, 40, "Power", &inner_value, 0, 10);
    ui_board(32, 20, 430, 200, 40, inner_fn);
    ui_scroll_end();
    ui_end();
    gx_end();
}
static void test_no_fling_from_pieces(void) {
    int feats = np_feats, i;
    float y;
    np_feats = 0;
    np_now += 1000;
    inner_frame();
    ui_pointer(PN_DOWN, 100, 400, 1, 1, 0);
    for (i = 1; i <= 10; i++) { np_now += 10; ui_pointer(PN_MOVE, 100 + 5 * i, 400 - 8 * i, 1, 1, 0); }
    ui_pointer(PN_UP, 150, 320, 1, 1, 0);
    inner_frame();
    ui_scroll_info(30, &y, 0, 0);
    CHECK(y == 0 && !ui_scroll_moving() && inner_value > 5);
    ui_pointer(PN_DOWN, 100, 450, 1, 1, 0);
    for (i = 1; i <= 10; i++) { np_now += 10; ui_pointer(PN_MOVE, 100, 450 - 8 * i, 1, 1, 0); }
    ui_pointer(PN_UP, 100, 370, 1, 1, 0);
    inner_frame();
    ui_scroll_info(30, &y, 0, 0);
    CHECK(y == 0 && !ui_scroll_moving() && inner_board);
    /* a mouse that moves after a slider was let go does not take hold of the page */
    np_feats = PF_SCROLL_BY_HAND;
    ui_pointer(PN_DOWN, 100, 400, 1, 0, 0);
    ui_pointer(PN_UP, 150, 400, 1, 0, 0);
    ui_pointer(PN_MOVE, 150, 380, 1, 0, 0);
    ui_pointer(PN_MOVE, 150, 340, 1, 0, 0);
    ui_scroll_info(30, &y, 0, 0);
    CHECK(y == 0);
    np_feats = feats;
}

/* ---- a log that follows its end ------------------------------------------------------------------------------------- */
static float log_h = 500;
static void follow_frame(void) {
    gx_begin(UI_BG);
    ui_begin();
    ui_scroll_begin_ex(20, 400, 220, 200, 100, log_h, UI_SCROLL_FOLLOW);
    ui_scroll_end();
    ui_end();
    gx_end();
}
static void follow_run(double ms) {
    double t;
    for (t = 0; t < ms; t += 16.7) { np_now += 16.7; follow_frame(); }
}
static float log_y(void) { float y; ui_scroll_info(20, &y, 0, 0); return y; }
static int mark_shown(void) {
    char out[4000];
    ui_layout(out, sizeof out);
    return strstr(out, "New messages") != 0;
}
static void test_follow(void) {
    int feats = np_feats;
    float y;
    np_feats = 0;
    np_now += 1000;
    log_h = 500;
    follow_frame();
    CHECK(log_y() == 400);                                      /* new on the screen: the newest line is at the foot */
    /* a line comes in: it scrolls into view, softly */
    log_h = 540;
    ui_scroll_news(20);
    follow_frame();
    CHECK(log_y() == 400 && ui_scroll_moving());
    follow_run(1000);
    CHECK(log_y() == 440 && !ui_scroll_moving() && !mark_shown());
    log_h = 560;
    follow_frame();
    follow_run(1000);
    CHECK(log_y() == 460);                                      /* growing contents with no news call are followed too */
    /* the player scrolls up to read: the log stays where it is, and says so */
    ui_wheel(450, 260, 0, -100);
    follow_run(500);
    CHECK(log_y() == 360 && !mark_shown());
    log_h = 600;
    ui_scroll_news(20);
    follow_run(1000);
    CHECK(log_y() == 360 && mark_shown());
    log_h = 620;
    ui_scroll_news(20);
    follow_run(1000);
    CHECK(log_y() == 360 && mark_shown());
    /* the mark takes the player to the end, and the log follows again */
    {
        char out[4000], *p;
        int x = 0, yy = 0, w = 0, h = 0;
        ui_layout(out, sizeof out);
        p = strstr(out, "b ");
        while (p && !strstr(p, "New messages")) p = strstr(p + 1, "b ");
        CHECK(p && sscanf(p, "b %d %d %d %d", &x, &yy, &w, &h) == 4);
        ui_pointer(PN_DOWN, (float)(x + w / 2), (float)(yy + h / 2), 1, 0, 0);
        ui_pointer(PN_UP, (float)(x + w / 2), (float)(yy + h / 2), 1, 0, 0);
        follow_run(1000);
    }
    CHECK(log_y() == 520 && !mark_shown());
    log_h = 640;
    ui_scroll_news(20);
    follow_run(1000);
    CHECK(log_y() == 540);
    /* scrolling back to the end also follows again, with no press on the mark */
    ui_wheel(450, 260, 0, -100);
    follow_run(500);
    log_h = 660;
    ui_scroll_news(20);
    follow_run(500);
    CHECK(mark_shown() && log_y() == 440);
    ui_wheel(450, 260, 0, 100);
    ui_wheel(450, 260, 0, 100);
    ui_wheel(450, 260, 0, 100);
    follow_run(500);
    CHECK(log_y() == 560 && !mark_shown());
    log_h = 680;
    ui_scroll_news(20);
    follow_run(1000);
    CHECK(log_y() == 580);
    /* a drag up and a fling away from the end stop following, and the keys End and Home work as on any area */
    ui_pointer(PN_DOWN, 450, 250, 1, 1, 0);
    np_now += 10; ui_pointer(PN_MOVE, 450, 280, 1, 1, 0);
    np_now += 10; ui_pointer(PN_MOVE, 450, 320, 1, 1, 0);
    np_now += 10; ui_pointer(PN_UP, 450, 320, 1, 1, 0);
    follow_run(3000);
    y = log_y();
    CHECK(y < 580);
    log_h = 700;
    ui_scroll_news(20);
    follow_run(1000);
    CHECK(log_y() == y && mark_shown());
    np_feats = PF_SCROLL_BY_HAND;
    ui_pointer(PN_MOVE, 450, 250, 1, 0, 0);
    CHECK(ui_key(PN_K_END, 0, 0) == 1);
    follow_run(1000);
    CHECK(log_y() == 600 && !mark_shown());
    CHECK(ui_key(PN_K_HOME, 0, 0) == 1);
    follow_run(1500);
    CHECK(log_y() == 0);
    np_feats = feats;
    /* an area that was not drawn for a frame is new again when it comes back, and shows its end */
    gx_begin(UI_BG); ui_begin(); ui_end(); gx_end();
    gx_begin(UI_BG); ui_begin(); ui_end(); gx_end();
    follow_frame();
    CHECK(log_y() == 600);
    /* a log that fits does not scroll, and has no mark */
    log_h = 80;
    follow_frame();
    CHECK(log_y() == 0 && !mark_shown());
}

int main(void) {
    test_cursor_and_bar();
    test_text_rows();
    test_scroll_by_hand();
    test_fling();
    test_no_fling_from_pieces();
    test_follow();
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
