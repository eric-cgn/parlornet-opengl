/* Tests of the core's drawing (gfx.c, text.c) through the test GL: a frame of flat shapes and text, and a scene
 * with every kind of item, keep the drawing contract and leave the matrix stacks as they found them. */
#include <stdio.h>
#include <string.h>
#include "../core/gfx.h"
#include "null_gl.h"
#include "null_platform.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void board_paint(pn_image *im, void *ctx) { pn_paint g = pn_linear(0, 0, (float)im->w, (float)im->h, 0x6d4a2d, 1, 0x5b3b23, 1); (void)ctx; pn_fill_rect(im, 0, 0, (float)im->w, (float)im->h, &g); }

int main(void) {
    gx_box b;
    gx_item it[12];
    gx_view v;
    float hs[72], w, bx, by, px, py;
    int i, frame;
    memset(&b, 0, sizeof b);
    for (frame = 0; frame < 3; frame++) {
        np_scale = frame == 2 ? 2.0f : 1.0f;
        gx_begin(0x14171b);
        b.color = 0x262c33; b.radius = 9; b.line = 1; b.edge = 0x343c46;
        gx_rect(10, 10, 120, 40, &b);
        w = gx_text("Roll the dice", 70, 30, 15, 600, 0xeef0f2, 1, GX_CENTER);
        CHECK(w > 50 && w < 150);
        gx_icon(GX_I_CHAT, 200, 10, 24, 0xffffff, 1);
        gx_clip(0, 0, 100, 100); gx_fill(0, 0, 200, 200, 0xff0000, 0.5f, 0); gx_unclip();
        memset(it, 0, sizeof it);
        it[0].t = GX_BOARD; it[0].w = 16; it[0].h = 11.6f; it[0].d = 0.5f; it[0].b = 0x3c2615; it[0].key = "bg"; it[0].paint = board_paint;
        it[1].t = GX_BOX; it[1].x = 8; it[1].y = 0.06f; it[1].w = 16; it[1].h = 0.12f; it[1].d = 0.3f; it[1].a = 0x5b3b23; it[1].r = 0.05f;
        it[2].t = GX_DISC; it[2].x = 2; it[2].y = 2; it[2].r = 0.46f; it[2].h = 0.2f; it[2].a = 0xf4efe5; it[2].kind = 1; it[2].ink = 0xcfc6b4;
        it[3].t = GX_DISC; it[3].x = 3; it[3].y = 2; it[3].r = 0.46f; it[3].h = 0.2f; it[3].a = 0xb3261e; it[3].text = "4"; it[3].ink2 = 0xffffff;
        it[4].t = GX_DIE; it[4].x = 10; it[4].y = 5.8f; it[4].w = 0.66f; it[4].a = 0xf7f3ea; it[4].ink = 0x1d1d1d; gx_die_face(5, 0.2f, it[4].q);
        it[5].t = GX_QUAD; it[5].x = 4; it[5].y = 4; it[5].w = 0.6f; it[5].h = 0.6f; it[5].shape = GX_DOT; it[5].a = 0x14110d; it[5].alpha = 0.9f;
        it[6].t = GX_TEXT; it[6].x = 1; it[6].y = 0.25f; it[6].text = "13"; it[6].size = 0.3f; it[6].a = 0xe6c98f;
        it[7].t = GX_SHADOW; it[7].x = 2; it[7].y = 2; it[7].r = 0.46f; it[7].alpha = 0.7f;
        it[8].t = GX_TILE; it[8].x = 6; it[8].y = 6; it[8].w = 0.9f; it[8].h = 0.9f; it[8].a = 0xfafafa; it[8].ink = 0x15181c; it[8].text = "Q"; it[8].sub = "10";
        for (i = 0; i < 72; i++) hs[i] = 20 + (i % 9);
        it[9].t = GX_TERRAIN; it[9].y = 60; it[9].heights = hs; it[9].nheights = 72; it[9].a = 0x5a8f3c; it[9].b = 0x6b4f2f; it[9].key = "t1"; it[9].d = 2;
        it[10].t = GX_DISC; it[10].x = 5; it[10].y = 5; it[10].r = 0.42f; it[10].h = 0.16f; it[10].a = 0x1b1c1f; it[10].b = 0xf3efe6; it[10].flip = 1.2f; it[10].ax = 1;
        memset(&v, 0, sizeof v);
        v.w = 16; v.h = 11.6f; v.tilt = 20; v.pad = 0.15f; v.z = 0.8f;
        gx_scene(0, 60, 600, 440, &v, it, 11, 0x121519);
        gx_project(8, 5.8f, 0, &px, &py);
        gx_unproject(px, py, 0, &bx, &by);
        CHECK(bx > 7.99f && bx < 8.01f && by > 5.79f && by < 5.81f);
        CHECK(px > 0 && px < 600 && py > 60 && py < 500);
        gx_end();
    }
    CHECK(gl_errors == 0);
    CHECK(gl_depth[0] == 0 && gl_depth[1] == 0 && gl_depth[2] == 0);
    CHECK(gl_draws > 30);
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("test_gfx: ok (%d calls, %d draws, %d textures)\n", gl_calls, gl_draws, gl_textures);
    return 0;
}
