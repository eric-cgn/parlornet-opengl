/* ParlorNet Play's core: fixed scenes for the pixel references. pn_test_scene(n) makes pn_frame() draw scene n with
 * the bitmap face instead of the program's screens, so each platform's drawing can be checked against the same
 * reference images. 0 goes back to the program. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "testscene.h"

int pn_test;

void pn_test_scene(int n) {
    pn_test = n;
    tx_test_font(n != 0);
    pf_redraw();
}

static void felt(pn_image *im, void *ctx) {
    float w = (float)im->w, h = (float)im->h, k = w / 16;
    pn_paint wood = pn_linear(0, 0, w, h, 0x6d4a2d, 1, 0x5b3b23, 1), fl = pn_radial(w / 2, h / 2, k, w * 0.5f, 0x24694f, 1, 0x174636, 1);
    pn_paint light = pn_solid(0xeadcc0, 1), dark = pn_solid(0x183a2f, 1);
    pn_path p;
    int c;
    (void)ctx;
    pn_fill_rect(im, 0, 0, w, h, &wood);
    pn_fill_rect(im, 0.5f * k, 0.5f * k, 15 * k, h - k, &fl);
    for (c = 0; c < 12; c++) {
        float cx = (c + 1.0f) * k + (c >= 6 ? k : 0);
        pn_path_begin(&p); pn_path_point(&p, cx - 0.48f * k, 0.5f * k); pn_path_point(&p, cx + 0.48f * k, 0.5f * k); pn_path_point(&p, cx, 5.1f * k); pn_path_close(&p);
        pn_fill(im, &p, c % 2 ? &dark : &light);
        pn_path_begin(&p); pn_path_point(&p, cx - 0.48f * k, h - 0.5f * k); pn_path_point(&p, cx, h - 5.1f * k); pn_path_point(&p, cx + 0.48f * k, h - 0.5f * k); pn_path_close(&p);
        pn_fill(im, &p, c % 2 ? &light : &dark);
    }
    tx_paint(im, "13", 1.0f * k, 0.25f * k, 0.24f * k, 600, 0xe6c98f, 1);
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

static void board(float w, float h) {
    gx_item it[16];
    gx_view v;
    int n = 0, i;
    memset(it, 0, sizeof it);
    it[n].t = GX_BOARD; it[n].w = 16; it[n].h = 11.6f; it[n].d = 0.5f; it[n].b = 0x3c2615; it[n].key = "ref-board"; it[n].paint = felt; n++;
    for (i = 0; i < 5; i++) {
        it[n].t = GX_SHADOW; it[n].x = 1; it[n].y = 0.96f + i * 0.92f; it[n].r = 0.46f; it[n].alpha = 0.7f; n++;
    }
    for (i = 0; i < 4; i++) {
        it[n].t = GX_DISC; it[n].x = 1; it[n].y = 0.96f + i * 0.92f; it[n].r = 0.46f; it[n].h = 0.2f;
        it[n].a = i % 2 ? 0xb3261e : 0xf4efe5; it[n].kind = 1; it[n].ink = i % 2 ? 0x7e1a14 : 0xcfc6b4; n++;
    }
    it[n].t = GX_DISC; it[n].x = 3; it[n].y = 10.6f; it[n].r = 0.46f; it[n].h = 0.2f; it[n].a = 0xb3261e; it[n].kind = 1; it[n].ink = 0x7e1a14;
    it[n].text = "4"; it[n].ink2 = 0xf4efe5; n++;
    it[n].t = GX_QUAD; it[n].x = 4; it[n].y = 10.6f; it[n].w = 0.62f; it[n].h = 0.62f; it[n].shape = GX_RING; it[n].a = 0xf4efe5; it[n].alpha = 0.95f; n++;
    it[n].t = GX_QUAD; it[n].x = 4; it[n].y = 10.6f; it[n].w = 0.5f; it[n].h = 0.5f; it[n].shape = GX_DOT; it[n].a = 0x14110d; it[n].alpha = 0.9f; n++;
    it[n].t = GX_DIE; it[n].x = 10.5f; it[n].y = 5.8f; it[n].w = 0.66f; it[n].a = 0xf7f3ea; it[n].ink = 0x1d1d1d; gx_die_face(5, -0.18f, it[n].q); n++;
    it[n].t = GX_DIE; it[n].x = 11.5f; it[n].y = 5.8f; it[n].w = 0.66f; it[n].a = 0x9d978b; it[n].ink = 0x1d1d1d; gx_die_face(3, 0.25f, it[n].q); n++;
    memset(&v, 0, sizeof v);
    v.w = 16; v.h = 11.6f; v.tilt = 20; v.pad = 0.15f; v.z = 0.8f;
    gx_scene(0, 0, w, h, &v, it, n, 0x121519);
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
