/* ParlorNet Play's core: the entry points the platform calls. For now it connects to the parlor and shows a title
 * with the server's greeting over two dice, which proves the drawing, the text and the connection end to end. The
 * screens come in later stages. */
#include <string.h>
#include "platform.h"
#include "pn_gl.h"
#include "gfx.h"
#include "text.h"
#include "pn_proto.h"
#include "testscene.h"

#define T_REDRAW 1
#define T_RETRY 2

static char status[96] = "Connecting to the game server" TX_ELLIPSIS;
static int up;

void pn_start(void) {
    pn_proto_reset();
    pf_conn_open();
    pf_label("ParlorNet Play");
    pf_redraw();
}

void pn_frame(void) {
    float w, h, q[4];
    gx_item it[3];
    gx_view v;
    gx_box card;
    const char *g = pn_proto_greeting();
    if (pn_test) { test_scene_draw(pn_test); return; }
    gx_begin(0x14171b);
    w = gx_w(); h = gx_h();
    memset(it, 0, sizeof it);
    it[0].t = GX_BOX; it[0].x = 2; it[0].y = 1.2f; it[0].w = 4; it[0].h = 2.4f; it[0].d = 0.2f; it[0].a = 0x1f5a47; it[0].r = 0.1f;
    it[1].t = GX_DIE; it[1].x = 1.4f; it[1].y = 1.2f; it[1].z = 0.2f; it[1].w = 0.8f; it[1].a = 0xf7f3ea; it[1].ink = 0x1d1d1d;
    gx_die_face(5, -0.2f, q); memcpy(it[1].q, q, sizeof q);
    it[2] = it[1]; it[2].x = 2.6f; gx_die_face(3, 0.3f, q); memcpy(it[2].q, q, sizeof q);
    memset(&v, 0, sizeof v);
    v.w = 4; v.h = 2.4f; v.tilt = 20; v.pad = 0.2f; v.z = 1;
    gx_scene(w * 0.2f, h * 0.38f, w * 0.6f, h * 0.4f, &v, it, 3, 0x14171b);
    memset(&card, 0, sizeof card);
    gx_text("ParlorNet Play", w / 2, h * 0.2f, 34, 600, 0xf6e7c8, 1, GX_CENTER);
    gx_text(g ? g : status, w / 2, h * 0.28f, 15, 400, 0xa3adb8, 1, GX_CENTER);
    gx_end();
}

void pn_timer(int id) {
    if (id == T_RETRY && !up) pf_conn_open();
    pf_redraw();
}

void pn_conn_up(void) { up = 1; strcpy(status, "Connected."); pf_redraw(); }
void pn_conn_bytes(const char *bytes, int n) { pn_proto_feed(bytes, n); pf_redraw(); }
void pn_conn_down(void) {
    up = 0;
    pn_proto_closed();
    strcpy(status, "The game server isn't answering.");
    pf_timer(T_RETRY, 5000);
    pf_redraw();
}
void pn_pointer(int kind, float x, float y, int id, int touch, int mods) { (void)kind; (void)x; (void)y; (void)id; (void)touch; (void)mods; }
void pn_wheel(float x, float y, float dx, float dy, int mods) { (void)x; (void)y; (void)dx; (void)dy; (void)mods; }
int pn_key(int key, int mods, int intext) { (void)key; (void)mods; (void)intext; return 0; }
void pn_text(const char *value, int caret) { (void)value; (void)caret; }
void pn_resize(void) { pf_redraw(); }
void pn_visible(int shown) { if (shown) pf_redraw(); }
void pn_route(void) {}
void pn_cred_submit(const char *name, const char *secret) { (void)name; (void)secret; }
void pn_cred_cancel(void) {}
void pn_push_state(int state, const char *kinds) { (void)state; (void)kinds; }
void pn_push_error(const char *text) { (void)text; }
