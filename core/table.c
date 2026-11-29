/* ParlorNet Play's core: a table. For now it names the table and leads back to the lobby; the board, the chat and
 * the games come next. */
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"

static char tid[12];
void table_open(const char *t) { s_cpy(tid, t, sizeof tid); A.screen = SC_TABLE; pf_label("ParlorNet Play. A table."); pf_redraw(); }
void table_close(void) { tid[0] = 0; }
void table_draw(void) {
    float s = ui_scale(), top;
    char t[48];
    app_area a;
    s_fmt(t, sizeof t, "Table %s", tid);
    a.y = app_bar("Lobby", "#/lobby", t); a.x = 0; a.w = gx_w(); a.h = gx_h() - a.y;
    top = a.y + 40 * s;
    gx_text(t, a.w / 2, top, 26 * s, 600 | TX_SERIF, UI_INK, 1, GX_CENTER);
    if (ui_button(ui_id("tbl", 1), a.w / 2 - 90 * s, top + 30 * s, 180 * s, 44 * s, "Back to the lobby", UI_PLAIN, 1)) app_go("#/lobby");
}
void table_timer(int id) { (void)id; }
int table_key(int key, int mods, int intext) { (void)key; (void)mods; (void)intext; return 0; }
void table_pointer_any(void) {}
const char *table_id(void) { return tid; }
void table_bghome_changed(void) {}
void table_palette_changed(void) {}
void table_lost(void) {}
