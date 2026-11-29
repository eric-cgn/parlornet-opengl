/* ParlorNet Play's core: the plain view, for a game Play has no board of its own for. It shows the game's view as
 * text, the legal moves as buttons and a field for a move as the protocol writes it, with Undo and Done for a game
 * whose turns are made of steps, and a link to the table's classic page where the parlor has one. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"
#include "game.h"

#define PL_LINES 60
static struct {
    char lines[PL_LINES][84];
    int nlines;
    char moves[60][40];
    int nmoves;
    ui_field_t f;
    float content;
} P;

static void pl_open(void) { memset(&P, 0, sizeof P); P.f.max = 70; }
static void pl_close(void) {}
static void pl_view(int n, const char **lines) {
    int i;
    P.nlines = 0; P.nmoves = 0;
    for (i = 0; i < n; i++) {
        const char *l = lines[i];
        if (s_starts(l, "M ")) { if (P.nmoves < 60) s_cpy(P.moves[P.nmoves++], l + 2, 40); continue; }
        if (s_starts(l, "V ") || s_starts(l, "CLIENT ")) continue;
        if (P.nlines < PL_LINES) {
            /* the status in the table's words, which name no requests */
            if (s_starts(l, "S ")) s_fmt(P.lines[P.nlines++], 84, "S %s", tb_common_of()->status);
            else s_cpy(P.lines[P.nlines++], l, 84);
        }
    }
}
static void pl_frame(double now, g_scene *sc) {
    (void)now;
    sc->view.w = 8; sc->view.h = 5; sc->view.tilt = 0; sc->view.pad = 0.2f; sc->bg = 0x14171b;
}
static void moved(const char *final) { (void)final; }
static void pl_overlay(float x, float y, float w, float h) {
    float s = ui_scale(), yy, off, cw = w > 720 * s ? 720 * s : w, cx = x + (w - cw) / 2, bx, by;
    int i;
    gx_fill(x, y, w, h, 0x14171b, 1, 0);
    off = ui_scroll_begin(ui_id("plain", 0), x, y, w, h, P.content);
    yy = y + off + 8 * s;
    yy += ui_para(A.classic[0] ? "Play shows this game as text. The table's classic page has the full board." : "Play shows this game as text.",
                  cx, yy, cw, 13.5f * s, 400, UI_MUTED, 1) + 6 * s;
    if (A.classic[0]) {
        if (ui_link(ui_id("plain", 1), cx, yy + 10 * s, "Open the classic page", 14 * s)) {
            char u[220];
            s_fmt(u, sizeof u, "%stable.htm?t=%s", A.classic, tb_tid());
            pf_open_url(u);
        }
        yy += 28 * s;
    }
    {
        float lh = 0;
        gx_box b;
        for (i = 0; i < P.nlines; i++) lh += ui_para(P.lines[i], 0, 0, cw - 20 * s, 13 * s, 400, UI_INK, 0);
        memset(&b, 0, sizeof b);
        b.color = 0x12161a; b.radius = 8 * s;
        gx_rect(cx, yy, cw, lh + 16 * s, &b);
        yy += 8 * s;
        for (i = 0; i < P.nlines; i++) yy += ui_para(P.lines[i], cx + 10 * s, yy, cw - 20 * s, 13 * s, 400, UI_INK, 1);
        yy += 16 * s;
    }
    if (tb_my_turn() && P.nmoves) {
        bx = cx; by = yy;
        for (i = 0; i < P.nmoves; i++) {
            float bw = gx_measure(P.moves[i], 14 * s, 600) + 22 * s;
            if (bx > cx && bx + bw > cx + cw) { bx = cx; by += 40 * s; }
            if (ui_button(ui_id("plainm", i), bx, by, bw, 34 * s, P.moves[i], UI_PLAIN, 1)) tb_mov(P.moves[i], moved);
            bx += bw + 6 * s;
        }
        yy = by + 46 * s;
    }
    if (tb_seat() >= 0 && !tb_over()) {
        if (ui_field(ui_id("plain", 2), cx, yy, cw - 100 * s, 42 * s, &P.f, "A move, as the protocol writes it", "A move") ||
            ui_button(ui_id("plain", 3), cx + cw - 92 * s, yy, 92 * s, 42 * s, "Move", UI_PLAIN, tb_my_turn())) {
            if (P.f.text[0]) { tb_mov(P.f.text, moved); ui_field_set(&P.f, ""); }
        }
        yy += 50 * s;
    }
    P.content = yy - (y + off);
    ui_scroll_end();
}
enum { A_UNDO = 1, A_DONE };
static int pl_actions(g_action *a, char *line, int size) {
    int n = 0;
    const app_game *g = app_game_of(tb_key());    /* whether its turns are made of steps */
    line[0] = 0;
    (void)size;
    if (tb_my_turn() && g && g->staged) {
        g_act(a, &n, A_DONE, "Done", GA_PRIMARY, 1);
        g_act(a, &n, A_UNDO, "Undo", GA_PLAIN, 1);
    }
    return n;
}
static void pl_act(int id) { if (id == A_UNDO) tb_und(); else if (id == A_DONE) tb_end(); }

const game_def g_plain = {"", "", pl_open, pl_close, pl_view, 0, 0, pl_frame, 0, 0, 0, 0, 0, pl_actions, pl_act, 0, pl_overlay, 0};
