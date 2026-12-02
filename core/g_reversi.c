/* ParlorNet Play's core: Reversi (reversi/1, docs/types/reversi-1.md in the server's repository). Discs drop onto
 * the felt and the captured ones turn over one after another, outward from the disc placed. Your legal squares are
 * marked on your turn with a dark dot in a light ring, and the last move is framed. On the keyboard the arrow keys
 * move a cursor, and Enter or the space bar plays only after the arrows moved it during this turn. */
#include <math.h>
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "str.h"
#include "game.h"

#define CELL 1.0f
#define BORDER 0.55f
#define RR 0.42f
#define HD 0.16f
#define MAXN 16
static const unsigned SEAT[2] = {0x1b1c1f, 0xf3efe6};

static struct {
    int n, cells[MAXN][MAXN], counts[2], turn, nmoves, last[2], has_last, cursor[2], has_cursor, hover[2], has_hover, aimed;
    char moves[64][4];
    /* animations: each square's drop or flip */
    struct { double start, dur; int kind, seat, from; float ax, ay; } anim[MAXN][MAXN];
    double next_at;
    int anim_now;
} V;

static float ease(float t) { return t < 0 ? 0 : t > 1 ? 1 : 1 - (1 - t) * (1 - t) * (1 - t); }
static float WB(void) { return V.n * CELL + 2 * BORDER; }
static void sq(int x, int y, char *out) { s_fmt(out, 4, "%c%d", 'a' + x, y + 1); }
static int parse_sq(const char *s, int *x, int *y) { *x = s[0] - 'a'; *y = (int)s_num(s + 1) - 1; return *x >= 0 && *y >= 0 && *x < V.n && *y < V.n; }
static float cx(int x) { return BORDER + (x + 0.5f) * CELL; }

static void rv_open(void) { memset(&V, 0, sizeof V); V.n = 8; V.turn = -1; memset(V.cells, 0xff, sizeof V.cells); }
static void rv_close(void) {}

static int legal(int x, int y) {
    char s[4];
    int i;
    sq(x, y, s);
    for (i = 0; i < V.nmoves; i++) if (s_eq(V.moves[i], s)) return 1;
    return 0;
}

static void rv_view(int n, const char **lines) {
    int i, x;
    V.nmoves = 0;
    for (i = 0; i < n; i++) {
        s_words w;
        const char *t;
        s_split(&w, lines[i]);
        t = s_word(&w, 0);
        if (s_eq(t, "BRD")) { V.n = (int)s_num(s_word(&w, 1)); if (V.n > MAXN) V.n = MAXN; if (V.n < 1) V.n = 8; }
        else if (s_eq(t, "R")) {
            int r = (int)s_num(s_word(&w, 1)) - 1;
            const char *row = s_word(&w, 2);
            if (r < 0 || r >= MAXN) continue;
            for (x = 0; x < MAXN; x++) V.cells[r][x] = row[x] && row[x] != '.' ? row[x] - '0' : -1;
        } else if (s_eq(t, "C")) { V.counts[0] = (int)s_num(s_word(&w, 1)); V.counts[1] = (int)s_num(s_word(&w, 2)); }
        else if (s_eq(t, "W")) { int tt = (int)s_num(s_word(&w, 1)); if (tt != V.turn) V.aimed = 0; V.turn = tt; }
        else if (s_eq(t, "M") && V.nmoves < 64) s_cpy(V.moves[V.nmoves++], s_word(&w, 1), 4);
    }
    if (!V.has_cursor && V.nmoves) V.has_cursor = parse_sq(V.moves[0], &V.cursor[0], &V.cursor[1]);
}

static void rv_event(const char *text, int quiet) {
    s_words w;
    int px, py, seat, i, f;
    double now, delay, t0, longest = 0;
    s_split(&w, text);
    if (!s_eq(s_word(&w, 0), "PUT")) return;
    seat = (int)s_num(s_word(&w, 1));
    if (!parse_sq(s_word(&w, 2), &px, &py)) return;
    V.last[0] = px; V.last[1] = py; V.has_last = 1;
    if (quiet || !tb_motion()) return;
    now = pf_now_ms(); delay = V.next_at - now > 0 ? V.next_at - now : 0; t0 = now + delay;
    V.anim[py][px].kind = 1; V.anim[py][px].start = t0; V.anim[py][px].dur = 320; V.anim[py][px].seat = seat;
    for (f = 0; f < w.n && !s_eq(w.w[f], "FLP"); f++) {}
    for (i = f + 1; i < w.n; i++) {
        int qx, qy, dist;
        double d;
        if (!parse_sq(w.w[i], &qx, &qy)) continue;
        dist = (qx - px < 0 ? px - qx : qx - px) > (qy - py < 0 ? py - qy : qy - py) ? (qx - px < 0 ? px - qx : qx - px) : (qy - py < 0 ? py - qy : qy - py);
        d = 260 + dist * 110;
        if (d + 420 > longest) longest = d + 420;
        V.anim[qy][qx].kind = 2; V.anim[qy][qx].start = t0 + d; V.anim[qy][qx].dur = 420; V.anim[qy][qx].from = 1 - seat;
        V.anim[qy][qx].ax = (float)(qx - px); V.anim[qy][qx].ay = (float)(qy - py);
    }
    V.next_at = t0 + (longest > 400 ? longest : 400);
    tb_sound(PF_SND_PLACE);
    if (f < w.n) tb_sound(PF_SND_FLIP);
    tb_redraw();
}

static int rv_describe(const char *text, char *out, int size) {
    s_words w;
    int f;
    s_split(&w, text);
    if (s_eq(s_word(&w, 0), "PUT")) {
        for (f = 0; f < w.n && !s_eq(w.w[f], "FLP"); f++) {}
        f = f < w.n ? w.n - f - 1 : 0;
        s_fmt(out, size, "%s plays %s, flipping %d disc%s", tb_name((int)s_num(s_word(&w, 1))), s_word(&w, 2), f, f == 1 ? "" : "s");
    } else if (s_eq(s_word(&w, 0), "PASS")) s_fmt(out, size, "%s has no move and passes", tb_name((int)s_num(s_word(&w, 1))));
    else if (s_eq(s_word(&w, 0), "END")) {
        if (s_eq(s_word(&w, 1), "win")) s_fmt(out, size, "Game over: %s wins, %s", tb_name((int)s_num(s_word(&w, 2))), s_word(&w, 3));
        else s_fmt(out, size, "Game over: a draw, %s", s_word(&w, 2));
    } else return 0;
    return 1;
}

static void play(int x, int y) {
    char s[4];
    if (!tb_my_turn() || !legal(x, y)) return;
    V.has_hover = 0;
    sq(x, y, s);
    tb_mov(s, 0);
}

static int cell_at(float px, float py, int *x, int *y) {
    float bx, by;
    tb_at(px, py, 0, &bx, &by);
    *x = (int)floor((bx - BORDER) / CELL); *y = (int)floor((by - BORDER) / CELL);
    return *x >= 0 && *y >= 0 && *x < V.n && *y < V.n;
}
static void rv_pointer(int kind, float px, float py, int id, int touch, int mods) {
    int x, y, in = cell_at(px, py, &x, &y);
    (void)id; (void)touch; (void)mods;
    if (kind == PN_MOVE || kind == PN_LEAVE) {
        int h = kind == PN_MOVE && in && tb_my_turn() && legal(x, y);
        if (h != V.has_hover || (h && (x != V.hover[0] || y != V.hover[1]))) { V.has_hover = h; V.hover[0] = x; V.hover[1] = y; tb_redraw(); }
        tb_cursor(h ? PF_CUR_POINTER : PF_CUR_DEFAULT);
    } else if (kind == PN_DOWN && in) { V.cursor[0] = x; V.cursor[1] = y; V.has_cursor = 1; play(x, y); tb_redraw(); }
}

/* where the squares are on the surface, in points, for the tests: "square x y" with x and y counted from 0 */
int rv_spots(char *out, int size) {
    int x, y, o = 0;
    float px, py;
    out[0] = 0;
    for (y = 0; y < V.n; y++) for (x = 0; x < V.n && o < size - 40; x++) {
        gx_project(cx(x), cx(y), 0, &px, &py);
        o += s_fmt(out + o, size - o, "square %d %d %d %d\n", x, y, (int)(px + 0.5f), (int)(py + 0.5f));
    }
    return o;
}

static int rv_key(int key, int mods) {
    int dx = key == PN_K_LEFT ? -1 : key == PN_K_RIGHT ? 1 : 0, dy = key == PN_K_UP ? -1 : key == PN_K_DOWN ? 1 : 0;
    (void)mods;
    if (!V.has_cursor) { V.cursor[0] = V.n / 2; V.cursor[1] = V.n / 2; V.has_cursor = 1; }
    if (dx || dy) {
        char m[80], s[4];
        int c;
        V.cursor[0] += dx; V.cursor[1] += dy;
        if (V.cursor[0] < 0) V.cursor[0] = 0;
        if (V.cursor[1] < 0) V.cursor[1] = 0;
        if (V.cursor[0] >= V.n) V.cursor[0] = V.n - 1;
        if (V.cursor[1] >= V.n) V.cursor[1] = V.n - 1;
        V.aimed = 1;
        sq(V.cursor[0], V.cursor[1], s);
        c = V.cells[V.cursor[1]][V.cursor[0]];
        s_fmt(m, sizeof m, "%s: %s", s, c < 0 ? (legal(V.cursor[0], V.cursor[1]) ? "empty, a legal move" : "empty") : c == tb_seat() ? "your disc" : "the other player's disc");
        tb_say(m);
        return 1;
    }
    /* a cursor left from before this turn plays nothing, so a stray Enter at the start of a turn does nothing */
    if (key == PN_K_ENTER || key == ' ') {
        if (V.aimed) play(V.cursor[0], V.cursor[1]);
        else tb_say("Move the cursor with the arrow keys first, then press Enter.");
        return 1;
    }
    return 0;
}

/* ---- drawing ------------------------------------------------------------------------------------------------- */
static void paint(pn_image *im, void *ctx) {
    float w = (float)im->w, k = w / WB(), b = BORDER * k, s = CELL * k;
    int i;
    pn_paint g = pn_linear(0, 0, w, (float)im->h, 0x4a3020, 1, 0x2c1c11, 1);
    pn_paint fg = pn_radial(w / 2, w / 2, s, w * 0.7f, 0x23805c, 1, 0x14533b, 1);
    pn_paint line = pn_solid(0x0c2f22, 1);
    (void)ctx;
    pn_fill_rect(im, 0, 0, w, (float)im->h, &g);
    pn_fill_rect(im, b, b, V.n * s, V.n * s, &fg);
    for (i = 0; i < 4000; i++) {
        pn_paint sp = pn_solid(i % 2 ? 0xffffff : 0x000000, 0.05f);
        pn_fill_rect(im, b + (float)((i * 131) % 997) / 997 * V.n * s, b + (float)((i * 71) % 991) / 991 * V.n * s, 1.2f, 1.2f, &sp);
    }
    for (i = 0; i <= V.n; i++) {
        float lw = s * 0.03f > 1 ? s * 0.03f : 1;
        pn_fill_rect(im, b + i * s - lw / 2, b, lw, V.n * s, &line);
        pn_fill_rect(im, b, b + i * s - lw / 2, V.n * s, lw, &line);
    }
    if (V.n == 8) {
        static const int D[4][2] = {{2, 2}, {6, 2}, {2, 6}, {6, 6}};
        for (i = 0; i < 4; i++) pn_fill_circle(im, b + D[i][0] * s, b + D[i][1] * s, s * 0.07f, &line);
    }
    for (i = 0; i < V.n; i++) {
        char t[4];
        t[0] = (char)('a' + i); t[1] = 0;
        tx_paint(im, t, b + (i + 0.5f) * s, b / 2, s * 0.28f * 1.3f, 600, 0xd9bf8c, 1);
        s_fmt(t, sizeof t, "%d", i + 1);
        tx_paint(im, t, b / 2, b + (i + 0.5f) * s, s * 0.28f * 1.3f, 600, 0xd9bf8c, 1);
    }
}

static void quad(g_scene *sc, float x, float y, float z, float w, int shape, unsigned c, float a) {
    gx_item *it = g_item(sc, GX_QUAD);
    it->x = x; it->y = y; it->z = z; it->w = w; it->h = w; it->shape = shape; it->a = c; it->alpha = a;
}

static void rv_frame(double now, g_scene *sc) {
    static char key[16];
    gx_item *it;
    int x, y, i, anim = 0;
    float wb = WB();
    s_fmt(key, sizeof key, "rv%d", V.n);
    sc->view.w = wb; sc->view.h = wb; sc->view.tilt = 16; sc->view.pad = 0.2f; sc->view.z = 0.6f; sc->bg = 0x121519;
    it = g_item(sc, GX_BOARD); it->w = wb; it->h = wb; it->d = 0.45f; it->b = 0x3a2617; it->key = key; it->paint = paint;
    if (tb_my_turn()) for (i = 0; i < V.nmoves; i++) {
        int qx, qy;
        if (!parse_sq(V.moves[i], &qx, &qy)) continue;
        if (V.has_hover && V.hover[0] == qx && V.hover[1] == qy) quad(sc, cx(qx), cx(qy), 0, 0.8f, GX_RING, 0xf3efe6, 0.95f);
        else {
            /* a legal square: a dark dot in a light ring, which reads on the felt's light and dark parts */
            quad(sc, cx(qx), cx(qy), 0, 0.36f, GX_DOT, 0xf3efe6, 0.9f);
            quad(sc, cx(qx), cx(qy), 0.002f, 0.28f, GX_DOT, 0x0d0f0e, 0.95f);
        }
    }
    if (V.has_last && V.cells[V.last[1]][V.last[0]] >= 0) quad(sc, cx(V.last[0]), cx(V.last[1]), 0, 0.96f, GX_FRAME, 0xe3a83c, 0.7f);
    if (V.has_cursor && tb_board_focused()) quad(sc, cx(V.cursor[0]), cx(V.cursor[1]), 0, 1, GX_FRAME, 0xffd27a, 0.95f);
    for (y = 0; y < V.n; y++) for (x = 0; x < V.n; x++) {
        int s = V.cells[y][x];
        float z = 0, flip = 0, ax = 0, ay = 0;
        if (V.anim[y][x].kind) {
            double t = (now - V.anim[y][x].start) / V.anim[y][x].dur;
            if (t >= 1) V.anim[y][x].kind = 0;
            else {
                anim = 1;
                if (V.anim[y][x].kind == 1) { if (t < 0) continue; s = V.anim[y][x].seat; z = (1 - ease((float)t)) * 1.6f; }
                else { s = V.anim[y][x].from; flip = ease((float)(t > 0 ? t : 0)) * 3.14159f; ax = V.anim[y][x].ax; ay = V.anim[y][x].ay; }
            }
        }
        if (s < 0 || s > 1) continue;
        it = g_item(sc, GX_SHADOW); it->x = cx(x); it->y = cx(y); it->r = RR * (1 + z * 0.2f); it->alpha = 0.7f - (z * 0.25f < 0.4f ? z * 0.25f : 0.4f);
        it = g_item(sc, GX_DISC); it->x = cx(x); it->y = cx(y); it->z = z; it->r = RR; it->h = HD; it->a = SEAT[s]; it->b = SEAT[1 - s];
        if (flip) {
            float l = (float)sqrt(ax * ax + ay * ay);
            it->flip = flip; it->ax = l > 0 ? ax / l : 1; it->ay = l > 0 ? ay / l : 0;
        }
    }
    V.anim_now = anim;
}
static int rv_animating(double now) { (void)now; return V.anim_now; }

static void rv_status(char *out, int size) {
    int i;
    s_fmt(out, size, "Dark %d, light %d.", V.counts[0], V.counts[1]);
    if (tb_my_turn() && V.nmoves) {
        s_cat(out, " Legal moves: ", size);
        for (i = 0; i < V.nmoves; i++) { if (i) s_cat(out, ", ", size); s_cat(out, V.moves[i], size); }
        s_cat(out, ".", size);
    }
}
static void rv_hint(char *out, int size) { s_cpy(out, V.nmoves ? "Your move: place a disc on a marked square" : "No move: the server passes for you", size); }
static int rv_actions(g_action *a, char *line, int size) {
    s_fmt(line, size, "%s (dark) %d, %s (light) %d", tb_name(0), V.counts[0], tb_name(1), V.counts[1]);
    (void)a;
    return 0;
}
static unsigned rv_seat_color(int s) { return s >= 0 && s < 2 ? SEAT[s] : 0; }

const game_def g_reversi = {"reversi/1", "Reversi", rv_open, rv_close, rv_view, rv_event, rv_describe, rv_frame, rv_animating,
                            rv_pointer, rv_key, rv_status, rv_hint, rv_actions, 0, rv_seat_color, 0, 0, 0, 0, 0, 0};
