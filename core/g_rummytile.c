/* ParlorNet Play's core: Rummy Tile Classic (rummytile/1, docs/types/rummytile-1.md in the server's repository).
 * Each set on the table lies on a mat, and the player places the mats where they like. The layout is this
 * machine's own, kept for each table, and the server keeps only the sets' order. Quiet cues say how a set stands,
 * with no words on the table. A set that is not valid yet lies on a red mat with a red edge, a set made or changed
 * this turn has a thin light edge, and the sets locked before your first meld have dim tiles. Your rack lies in a
 * flat tray under them, sorted by color or by number.
 *
 * Pick tiles on the rack and put them into a set or a new one. Pick a tile on the table and move it to another set,
 * to a new set or back to your rack. Pick a set by its mat and join it onto another, or split a set before a picked
 * tile. Each of these is one step for the server, and Undo, Reset and Done are around the board with Draw or Pass.
 * The board zooms, never below the size that fits the table in rows in table order, and pans.
 *
 * Tiles are ParlorNet's own. They are flat, with the number drawn in its family's color, and the joker is a star.
 * Enter and the space bar never end a turn, draw or pass. D ends a turn that is ready to count. Drawing, passing
 * and taking back a turn that would not count need the button, or Shift and D. */
#include <math.h>
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "pal.h"
#include "game.h"

/* The sizes are in board units. */
#define TW 0.74f
#define TH 1.0f
#define GX 0.05f
#define STEP (TW + GX)
#define SETGAP 0.5f
#define LABEL 0.4f
#define ROWGAP 0.2f
#define PADX 0.3f
#define CHIP 0.56f
#define CHIPTEXT 0.32f
#define RLABEL 0.5f
#define TRAYPAD 0.14f
/* The table's grid is half a tile across and a row down. A set of n tiles takes 2n columns and one more for the gap. */
#define HS (STEP / 2)
#define RH (LABEL + TH + ROWGAP)
#define GRIP 0.34f
#define MATPAD 0.12f
#define MATBOT 0.1f
#define MAXC 160
#define MAXR 40
#define ZOOMMAX 3.5f
#define ZOOMBAR 56.0f          /* the width, in points, that the zoom buttons take at the right edge */

#define ACCENT UI_FOCUS
#define BAD UI_DANGER
#define GOOD UI_OK
#define BG 0x121519

#define MAXSETS 99
#define MAXT 13
#define NT 53                   /* a tile's code is its color times 13 plus its number less one, and the joker is 52 */
#define JOKER 52
#define RACKMAX 110
#define TILES 128

static const char FAM[] = "RBKY";
static const char *FNAME[4] = {"red", "blue", "black", "yellow"};

typedef struct { int n; unsigned char t[MAXT]; } tiles_t;
typedef struct { int k, changed; char kind; tiles_t s; } set_t;

enum { TP_NONE, TP_OK, TP_SETS, TP_MELD, TP_JOKER };
enum { H_NONE, H_SPLIT, H_RACK, H_TRAY, H_TILE, H_SET, H_NEW, H_TABLE };
typedef struct { int type, k, p, i; float x, y; } hit_t;

/* ---- the layout, in board units ---- */
typedef struct { int k, idx, id, c, r, n; float x0, x1, y; } lset;
typedef struct { int code, where, k, p, i, anim; float x, y, fx, fy, fz; double t0, dur; } ltile;    /* where is 0 on the table, 1 on the rack */
typedef struct { char text[48]; int seat; float x, y, w; } lchip;
typedef struct {
    float W, BW, H, Hf, head, top, table_end, rlabel_y;
    int has_tray, has_result;
    float tray_x, tray_y, tray_w, tray_h, res_y, res_h;
    lchip chips[5];
    int nchips;
    lset sets[MAXSETS];
    int nsets;
    ltile tiles[TILES];
    int ntiles;
    float nz_x, nz_y, nz_w, nz_h;
    int zone_c, zone_r;
} layout_t;

/* a set's place on the grid */
typedef struct { int id, c, r, n; } place_t;

#define POS 400
#define HINTS 64
#define GONE 80

static struct {
    /* what the view says */
    int started, pool, nseats, counts[4], melded[4], gone[4], turn;
    set_t sets[MAXSETS];
    int nsets;
    unsigned char rack[RACKMAX], shown[RACKMAX];
    int nrack;
    int has_tp, tp_n, tp_pts, tp_code;
    int sort_number;
    /* what is picked: rack tiles in the order picked (indices into the shown rack), a table tile or a set */
    int pick[RACKMAX], npick, sel_k, sel_p, sel_set;
    /* ids[i] names sets[i] while it stays on the table, and pos keeps each id's place */
    int ids[MAXSETS];
    struct { int id, c, r, size; } pos[POS];
    int npos;
    struct { int id, kind, c, r, beside; } hints[HINTS];   /* kind 1 means at (c, r), and 2 beside the set beside */
    int nhints;
    struct { int id; tiles_t key; } gone_sets[GONE];
    int ngone;
    tiles_t known[MAXSETS];
    int known_ids[MAXSETS], nknown, nid;
    /* tr follows which set is which through each step's events */
    struct { int on, bad, n, step_seat, step_src; tiles_t sets[MAXSETS]; int ids[MAXSETS]; } tr;
    struct { int on, c, r; double at; } pending;
    int place_dirty, layout_rev, version, anim_version;
    /* the state of the turn */
    int last_turn, steps, busy, aimed, kbd, cursor;
    double armed;
    char what[160];
    /* the state of the pointer */
    struct { int on, moved, type, k, p, i; float x, y, sx, sy, ox, oy; } drag;
    struct { int on; hit_t h; } down;
    struct { int on, moving; float x, y; } pan;
    struct { int id; float x, y; } ptrs[4];
    int nptrs;
    struct { int on; float d, mx, my; } pinch;
    /* once the player zooms or pans, s is the points a board unit takes and (cx, cy) the window's middle */
    struct { int on; float s, cx, cy; } zoom;
    float pinch_s, pinch_cx, pinch_cy;
    /* the last frame drew the board in this rectangle of the surface */
    float vx, vy, vw, vh;
    float cur_w;
    char lay_key[400];
    int have_layout, animating;
    unsigned pal_hash;
} R;

static layout_t L, scratch;
static ltile prev[TILES];
static int nprev;

/* ---- tiles ---------------------------------------------------------------------------------------------------- */
static int tfam(int c) { return c == JOKER ? 4 : c / 13; }
static int tnum(int c) { return c == JOKER ? 99 : c % 13 + 1; }
static void tile_text(int c, char *out) {
    if (c == JOKER) { s_cpy(out, "J", 4); return; }
    s_fmt(out, 4, "%c%d", FAM[c / 13], c % 13 + 1);
}
static void tile_word(int c, char *out, int size) {
    if (c == JOKER) s_cpy(out, "joker", size); else s_fmt(out, size, "%s %d", FNAME[c / 13], c % 13 + 1);
}
/* Returns the code of the tile written at s ("R7", "B13", "J") and sets len to its length, or returns -1. */
static int tile_parse(const char *s, int *len) {
    int f, n = 0, k = 1;
    if (s[0] == 'J' || s[0] == 'j') { *len = 1; return JOKER; }
    for (f = 0; f < 4 && FAM[f] != s_upper(s[0]); f++) {}
    if (f == 4) return -1;
    while (s[k] >= '0' && s[k] <= '9' && k < 3) n = n * 10 + (s[k++] - '0');
    if (n < 1 || n > 13) return -1;
    *len = k;
    return f * 13 + n - 1;
}
static void words_of(const tiles_t *t, char *out, int size) {
    int i;
    char w[16];
    out[0] = 0;
    for (i = 0; i < t->n; i++) { tile_word(t->t[i], w, sizeof w); if (i) s_cat(out, ", ", size); s_cat(out, w, size); }
}
static int keys_eq(const tiles_t *a, const tiles_t *b) { return a->n == b->n && !memcmp(a->t, b->t, (size_t)a->n); }
/* counts the tiles two sets have in common */
static int common(const tiles_t *a, const tiles_t *b) {
    int m[NT], i, n = 0;
    memset(m, 0, sizeof m);
    for (i = 0; i < a->n; i++) m[a->t[i]]++;
    for (i = 0; i < b->n; i++) if (m[b->t[i]] > 0) { m[b->t[i]]--; n++; }
    return n;
}
static int by_color(int a, int b) { return tfam(a) != tfam(b) ? tfam(a) - tfam(b) : tnum(a) - tnum(b); }
static int by_number(int a, int b) { return tnum(a) != tnum(b) ? tnum(a) - tnum(b) : tfam(a) - tfam(b); }
static void sort_rack(void) {
    int i, j;
    memcpy(R.shown, R.rack, (size_t)R.nrack);
    for (i = 1; i < R.nrack; i++) {
        unsigned char t = R.shown[i];
        for (j = i; j > 0 && (R.sort_number ? by_number(R.shown[j - 1], t) : by_color(R.shown[j - 1], t)) > 0; j--) R.shown[j] = R.shown[j - 1];
        R.shown[j] = t;
    }
}

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static float ease(float t) { return t < 0 ? 0 : t > 1 ? 1 : 1 - (1 - t) * (1 - t) * (1 - t); }
static const char *plural(int n, const char *one, const char *many, char *out, int size) {
    s_fmt(out, size, "%d %s", n, n == 1 ? one : many);
    return out;
}

static int me(void) { return tb_seat(); }
static int mine(void) { return tb_my_turn(); }
static set_t *set_of(int k) { return k >= 1 && k <= R.nsets ? &R.sets[k - 1] : 0; }
static int locked(const set_t *s) { int m = me(); return m >= 0 && m < 4 && !R.melded[m] && !s->changed; }
static int staged(void) {
    int i;
    if (R.has_tp && R.tp_n > 0) return 1;
    for (i = 0; i < R.nsets; i++) if (R.sets[i].changed) return 1;
    return 0;
}
static int ready(void) { return R.has_tp && R.tp_code == TP_OK; }

/* ---- the places of sets: the grid ------------------------------------------------------------------------------ */
static int pos_find(int id) { int i; for (i = 0; i < R.npos; i++) if (R.pos[i].id == id) return i; return -1; }
static int in_list(const int *list, int n, int id) { int i; for (i = 0; i < n; i++) if (list[i] == id) return 1; return 0; }
static void pos_gc(void) {
    int i, k = 0, g;
    for (i = 0; i < R.npos; i++) {
        int keep = in_list(R.ids, R.nsets, R.pos[i].id) || in_list(R.known_ids, R.nknown, R.pos[i].id);
        for (g = 0; g < R.ngone && !keep; g++) keep = R.gone_sets[g].id == R.pos[i].id;
        if (keep) R.pos[k++] = R.pos[i];
    }
    R.npos = k;
}
static void pos_put(int id, int c, int r, int size) {
    int i = pos_find(id);
    if (i < 0) {
        if (R.npos == POS) pos_gc();
        if (R.npos == POS) { memmove(R.pos, R.pos + 1, sizeof R.pos[0] * (POS - 1)); R.npos--; }
        i = R.npos++;
    }
    R.pos[i].id = id; R.pos[i].c = c; R.pos[i].r = r; R.pos[i].size = size;
}
static int hint_find(int id) { int i; for (i = 0; i < R.nhints; i++) if (R.hints[i].id == id) return i; return -1; }
static void hint_del(int id) { int i = hint_find(id); if (i >= 0) R.hints[i] = R.hints[--R.nhints]; }
static void hint_put(int id, int kind, int c, int r, int beside) {
    int i = hint_find(id);
    if (i < 0) { if (R.nhints == HINTS) { memmove(R.hints, R.hints + 1, sizeof R.hints[0] * (HINTS - 1)); R.nhints--; } i = R.nhints++; }
    R.hints[i].id = id; R.hints[i].kind = kind; R.hints[i].c = c; R.hints[i].r = r; R.hints[i].beside = beside;
}
static void gone_push(int id, const tiles_t *key) {
    if (R.ngone == GONE) { memmove(R.gone_sets, R.gone_sets + 1, sizeof R.gone_sets[0] * (GONE - 1)); R.ngone--; }
    R.gone_sets[R.ngone].id = id; R.gone_sets[R.ngone].key = *key; R.ngone++;
}

static int fits(const place_t *list, int n, int c, int r, int len, int except) {
    int i;
    if (c < 0 || r < 0) return 0;
    for (i = 0; i < n; i++) {
        const place_t *q = &list[i];
        if (q->id != except && q->r == r && c < q->c + 2 * q->n + 1 && q->c < c + 2 * len + 1) return 0;
    }
    return 1;
}
static int rows_of(const place_t *list, int n, int except) {
    int i, m = 0;
    for (i = 0; i < n; i++) if (list[i].id != except && list[i].r + 1 > m) m = list[i].r + 1;
    return m;
}
/* finds the free place nearest (c0, r0), inside the board's columns where it can when keep is set */
static void nearest(const place_t *list, int n, int len, int c0, int r0, int nc, int keep, int except, int *oc, int *orow) {
    int rows = rows_of(list, n, except), cmax, r, c, bc = 1000000000, found = 0;
    if (r0 > rows) rows = r0;
    rows++;
    cmax = (nc > c0 + 2 * len ? nc : c0 + 2 * len) + 2 * len;
    if (cmax > MAXC) cmax = MAXC;
    for (r = 0; r <= rows && r <= MAXR; r++) for (c = 0; c <= cmax; c++) {
        int cost = (c > c0 ? c - c0 : c0 - c) + 4 * (r > r0 ? r - r0 : r0 - r) + (keep && c + 2 * len > nc ? 12 : 0);
        if (cost < bc && fits(list, n, c, r, len, except)) { bc = cost; *oc = c; *orow = r; found = 1; }
    }
    if (!found) { *oc = 0; *orow = rows_of(list, n, except); }
}
/* finds the first free place row by row inside the board's columns, or the first free row for a wider set */
static void reading(const place_t *list, int n, int len, int nc, int *oc, int *orow) {
    int rows = rows_of(list, n, -1), r, c;
    for (r = 0; r < rows; r++) for (c = 0; c + 2 * len <= nc; c++) if (fits(list, n, c, r, len, -1)) { *oc = c; *orow = r; return; }
    if (2 * len > nc) for (r = 0; r < rows; r++) if (fits(list, n, 0, r, len, -1)) { *oc = 0; *orow = r; return; }
    *oc = 0; *orow = rows;
}
static int cols(float w) { return (int)floor((w - 2 * PADX + GX) / HS + 1e-4f); }

/* ---- the layout kept on this machine ----------------------------------------------------------------------------
 * Each set's place is kept with its tiles, so the sets are found again after a reload. The text is
 * "1|next|id,c,r,R7B7K7|...". */
static void save(void) {
    static char buf[6000];
    char t[64], tt[4];
    int i, j;
    s_fmt(buf, sizeof buf, "1|%d", R.nid);
    for (i = 0; i < R.nsets; i++) {
        int p = pos_find(R.ids[i]);
        s_fmt(t, sizeof t, "|%d,%d,%d,", R.ids[i], p >= 0 ? R.pos[p].c : 0, p >= 0 ? R.pos[p].r : 0);
        s_cat(buf, t, sizeof buf);
        for (j = 0; j < R.sets[i].s.n; j++) { tile_text(R.sets[i].s.t[j], tt); s_cat(buf, tt, sizeof buf); }
    }
    tb_store_set("rtlayout", buf);
    tb_store_recent("rtlayout", 8);
}
static void restore(void) {
    static char buf[6000];
    const char *p;
    int maxid = 0;
    if (tb_store_get("rtlayout", buf, sizeof buf) <= 0 || !s_starts(buf, "1|")) return;
    p = buf + 2;
    R.nid = (int)s_num(p);
    while (*p && *p != '|') p++;
    while (*p == '|' && R.nknown < MAXSETS) {
        int id, c, r, len, code;
        tiles_t t;
        p++;
        id = (int)s_num(p); while (*p >= '0' && *p <= '9') p++;
        if (*p++ != ',') break;
        c = (int)s_num(p); while (*p >= '0' && *p <= '9') p++;
        if (*p++ != ',') break;
        r = (int)s_num(p); while (*p >= '0' && *p <= '9') p++;
        if (*p++ != ',') break;
        t.n = 0;
        while (*p && *p != '|' && (code = tile_parse(p, &len)) >= 0 && t.n < MAXT) { t.t[t.n++] = (unsigned char)code; p += len; }
        while (*p && *p != '|') p++;
        if (id <= 0 || !t.n) continue;
        pos_put(id, c < 0 ? 0 : c, r < 0 ? 0 : r, t.n);
        R.known[R.nknown] = t; R.known_ids[R.nknown++] = id;
        if (id > maxid) maxid = id;
    }
    if (R.nid <= maxid) R.nid = maxid + 1;
}

/* ---- which set is which -------------------------------------------------------------------------------------------
 * The events of each step say which set is which when they agree with the view, and otherwise the tiles do. The new
 * view's sets are matched against the last by the same tiles in order, then by sets put back as they were (after an
 * undo or a reset), then by the most tiles in common in order. The rest are new. A new set goes beside the set most
 * of its tiles came from (a split, or a tile moved to a new set), or where that set was, or where the player put
 * it. */
static int AD[MAXSETS + 1][MAXSETS + 1], AW[MAXSETS][MAXSETS];
static const tiles_t *m_old, *m_new;
static const int *m_ro, *m_rn;
static int w_same(int a, int b) { return keys_eq(&m_old[a], &m_new[b]) ? 1000 + m_old[a].n : 0; }
static int w_common(int a, int b) { return common(&m_old[m_ro[a]], &m_new[m_rn[b]]); }
/* finds the pairs (a, b), rising in both, whose w adds up to the most (each w above 0) */
static int align(int n1, int n2, int (*w)(int, int), int *pa, int *pb) {
    int i, j, n = 0;
    for (i = 0; i <= n1; i++) AD[i][n2] = 0;
    for (j = 0; j <= n2; j++) AD[n1][j] = 0;
    for (i = n1 - 1; i >= 0; i--) for (j = n2 - 1; j >= 0; j--) {
        int x = AW[i][j] = w(i, j), best = AD[i + 1][j] > AD[i][j + 1] ? AD[i + 1][j] : AD[i][j + 1];
        if (x > 0 && x + AD[i + 1][j + 1] > best) best = x + AD[i + 1][j + 1];
        AD[i][j] = best;
    }
    i = 0; j = 0;
    while (i < n1 && j < n2) {
        if (AW[i][j] > 0 && AD[i][j] == AW[i][j] + AD[i + 1][j + 1]) { pa[n] = i; pb[n] = j; n++; i++; j++; }
        else if (AD[i][j] == AD[i + 1][j]) i++;
        else j++;
    }
    return n;
}
/* gives the place the player chose for a set they are making, if it is recent */
static int take_pending(int take, int *c, int *r) {
    if (!R.pending.on || pf_now_ms() - R.pending.at > 20000) { R.pending.on = 0; return 0; }
    *c = R.pending.c; *r = R.pending.r;
    if (take) R.pending.on = 0;
    return 1;
}
static void match(const tiles_t *old_t, const int *old_ids, int nold, const tiles_t *new_t, int nnew, int *out) {
    static int used[MAXSETS], pa[MAXSETS], pb[MAXSETS], ro[MAXSETS], rn[MAXSETS];
    int i, j, g, n, nro = 0, nrn = 0;
    memset(used, 0, sizeof used);
    for (j = 0; j < nnew; j++) out[j] = 0;
    m_old = old_t; m_new = new_t;
    n = align(nold, nnew, w_same, pa, pb);
    for (i = 0; i < n; i++) { out[pb[i]] = old_ids[pa[i]]; used[pa[i]] = 1; }
    for (j = 0; j < nnew; j++) {
        if (out[j]) continue;
        for (g = R.ngone - 1; g >= 0; g--) {
            int id = R.gone_sets[g].id;
            if (keys_eq(&R.gone_sets[g].key, &new_t[j]) && !in_list(out, nnew, id) && !in_list(old_ids, nold, id)) {
                out[j] = id;
                memmove(&R.gone_sets[g], &R.gone_sets[g + 1], sizeof R.gone_sets[0] * (size_t)(R.ngone - g - 1));
                R.ngone--;
                break;
            }
        }
    }
    for (i = 0; i < nold; i++) if (!used[i]) ro[nro++] = i;
    for (j = 0; j < nnew; j++) if (!out[j]) rn[nrn++] = j;
    m_ro = ro; m_rn = rn;
    n = align(nro, nrn, w_common, pa, pb);
    for (i = 0; i < n; i++) {
        int id = old_ids[ro[pa[i]]];
        if (!in_list(out, nnew, id)) { out[rn[pb[i]]] = id; used[ro[pa[i]]] = 1; }
    }
    for (j = 0; j < nnew; j++) {
        int id, best = -1, bn = 0, c, r;
        if (out[j]) continue;
        id = R.nid++;
        for (i = 0; i < nold; i++) { int x = common(&old_t[i], &new_t[j]); if (x > bn) { bn = x; best = i; } }
        if (take_pending(1, &c, &r)) hint_put(id, 1, c, r, 0);
        else if (best >= 0) {
            int p = pos_find(old_ids[best]);
            if (in_list(out, nnew, old_ids[best])) hint_put(id, 2, 0, 0, old_ids[best]);
            else if (p >= 0) hint_put(id, 1, R.pos[p].c, R.pos[p].r, 0);
        }
        out[j] = id;
    }
    for (i = 0; i < nold; i++) if (!in_list(out, nnew, old_ids[i])) gone_push(old_ids[i], &old_t[i]);
}
/* Each step's events change the table exactly. DEL k removes a set, and SET k changes one or, one past the last, adds one. */
static void track(const char *text) {
    s_words w;
    const char *k;
    int i, len, code;
    if (!R.tr.on || R.tr.bad) return;
    s_split(&w, text);
    k = s_word(&w, 0);
    if (s_eq(k, "PUT") || s_eq(k, "MOVE") || s_eq(k, "BACK") || s_eq(k, "MERGE") || s_eq(k, "SPLIT")) {
        int src = (int)s_num(s_word(&w, 2));
        R.tr.step_seat = (int)s_num(s_word(&w, 1));
        R.tr.step_src = !s_eq(k, "PUT") && src >= 1 && src <= R.tr.n ? R.tr.ids[src - 1] : -1;
    } else if (s_eq(k, "DEL")) {
        int d = (int)s_num(s_word(&w, 1));
        if (d < 1 || d > R.tr.n) { R.tr.bad = 1; return; }
        gone_push(R.tr.ids[d - 1], &R.tr.sets[d - 1]);
        memmove(&R.tr.ids[d - 1], &R.tr.ids[d], sizeof R.tr.ids[0] * (size_t)(R.tr.n - d));
        memmove(&R.tr.sets[d - 1], &R.tr.sets[d], sizeof R.tr.sets[0] * (size_t)(R.tr.n - d));
        R.tr.n--;
    } else if (s_eq(k, "SET")) {
        int d = (int)s_num(s_word(&w, 1)), id, c, r;
        tiles_t t;
        t.n = 0;
        for (i = 3; i < w.n && t.n < MAXT; i++) if ((code = tile_parse(w.w[i], &len)) >= 0) t.t[t.n++] = (unsigned char)code;
        if (d >= 1 && d <= R.tr.n) { R.tr.sets[d - 1] = t; return; }
        if (d != R.tr.n + 1 || R.tr.n >= MAXSETS) { R.tr.bad = 1; return; }
        id = R.nid++;
        if (R.tr.step_seat == me() && take_pending(1, &c, &r)) hint_put(id, 1, c, r, 0);
        else if (R.tr.step_src > 0) {
            int p = pos_find(R.tr.step_src);
            if (in_list(R.tr.ids, R.tr.n, R.tr.step_src)) hint_put(id, 2, 0, 0, R.tr.step_src);
            else if (p >= 0) hint_put(id, 1, R.pos[p].c, R.pos[p].r, 0);
        }
        R.tr.ids[R.tr.n] = id; R.tr.sets[R.tr.n] = t; R.tr.n++;
    } else if (s_eq(k, "RESET") || s_eq(k, "UNDO") || s_eq(k, "UNDONE")) R.tr.bad = 1;
}
/* Every set gets a place. Those that have one keep it (a set that grew first, so a neighbor moves aside for it),
 * new ones go where their hint says or in the first free place, and nothing overlaps. */
static void ensure_placed(int nc) {
    static place_t list[MAXSETS];
    static int order[MAXSETS];
    int n = 0, no = 0, i, pass;
    if (!R.place_dirty) return;
    R.place_dirty = 0;
    /* the sets that grew come first, then the rest that have a place, then the new ones */
    for (pass = 0; pass < 3; pass++) for (i = 0; i < R.nsets; i++) {
        int p = pos_find(R.ids[i]), kind = p < 0 ? 2 : R.pos[p].size < R.sets[i].s.n ? 0 : 1;
        if (kind == pass) order[no++] = i;
    }
    for (i = 0; i < no; i++) {
        int s = order[i], id = R.ids[s], len = R.sets[s].s.n, p = pos_find(id), c = 0, r = 0;
        if (p >= 0) {
            c = R.pos[p].c; r = R.pos[p].r;
            if (!fits(list, n, c, r, len, -1)) nearest(list, n, len, c, r, nc, 0, -1, &c, &r);
        } else {
            int h = hint_find(id), b, src = -1;
            if (h >= 0 && R.hints[h].kind == 2) for (b = 0; b < n; b++) if (list[b].id == R.hints[h].beside) src = b;
            if (h >= 0 && R.hints[h].kind == 1) {
                c = R.hints[h].c; r = R.hints[h].r;
                if (!fits(list, n, c, r, len, -1)) nearest(list, n, len, c, r, nc, 1, -1, &c, &r);
            } else if (src >= 0) nearest(list, n, len, list[src].c + 2 * list[src].n + 1, list[src].r, nc, 1, -1, &c, &r);
            else reading(list, n, len, nc, &c, &r);
        }
        pos_put(id, c, r, len);
        hint_del(id);
        list[n].id = id; list[n].c = c; list[n].r = r; list[n].n = len; n++;
    }
    save();
}

/* ---- the view and the events --------------------------------------------------------------------------------- */
static void clear_sel(void) { R.npick = 0; R.sel_k = 0; R.sel_p = 0; R.sel_set = 0; }

static void rt_open(void) {
    char v[16];
    memset(&R, 0, sizeof R);
    R.turn = -1; R.last_turn = -2; R.cursor = -1; R.nid = 1; R.place_dirty = 1;
    R.sort_number = pf_store_get("rtsort", v, sizeof v) > 0 && s_eq(v, "number");
    restore();
    L.nsets = 0; L.ntiles = 0; nprev = 0;
}
static void rt_close(void) {}

static void rt_view(int n, const char **lines) {
    static set_t ns[MAXSETS];
    static tiles_t keys[MAXSETS];
    static int nids[MAXSETS];
    static unsigned char rack[RACKMAX];
    int i, j, nn = 0, nrack = 0, rack_same, table_same, same, changed_ids, turn = -1, started = 0;
    int has_tp = 0, tp_n = 0, tp_pts = -1, tp_code = TP_NONE, nseats = 0;
    for (i = 0; i < n; i++) {
        s_words w;
        const char *t;
        int len, code;
        s_split(&w, lines[i]);
        t = s_word(&w, 0);
        if (s_eq(t, "P") && w.n >= 2) { R.pool = (int)s_num(w.w[1]); started = 1; }
        else if (s_eq(t, "C")) { for (j = 1; j < w.n && j <= 4; j++) R.counts[j - 1] = (int)s_num(w.w[j]); nseats = w.n - 1 > 4 ? 4 : w.n - 1; }
        else if (s_eq(t, "I")) { for (j = 1; j < w.n && j <= 4; j++) R.melded[j - 1] = s_eq(w.w[j], "1"); }
        else if (s_eq(t, "G")) { for (j = 1; j < w.n && j <= 4; j++) R.gone[j - 1] = s_eq(w.w[j], "1"); }
        else if (s_eq(t, "W")) turn = s_eq(s_word(&w, 1), "-") ? -1 : (int)s_num(s_word(&w, 1));
        else if (s_eq(t, "ST") && w.n >= 3 && nn < MAXSETS) {
            set_t *s = &ns[nn++];
            s->k = (int)s_num(w.w[1]); s->kind = w.w[2][0]; s->changed = strchr(w.w[2], '*') != 0;
            s->s.n = 0;
            for (j = 3; j < w.n && s->s.n < MAXT; j++) if ((code = tile_parse(w.w[j], &len)) >= 0) s->s.t[s->s.n++] = (unsigned char)code;
        } else if (s_eq(t, "H")) {
            for (j = 1; j < w.n && nrack < RACKMAX; j++) if ((code = tile_parse(w.w[j], &len)) >= 0) rack[nrack++] = (unsigned char)code;
        } else if (s_eq(t, "TP") && w.n >= 4) {
            const char *c = w.w[3];
            has_tp = 1; tp_n = (int)s_num(w.w[1]); tp_pts = s_eq(w.w[2], "-") ? -1 : (int)s_num(w.w[2]);
            tp_code = s_eq(c, "ok") ? TP_OK : s_eq(c, "sets") ? TP_SETS : s_eq(c, "meld") ? TP_MELD : s_eq(c, "joker") ? TP_JOKER : TP_NONE;
        }
    }
    if (started) R.started = 1;
    if (nseats) R.nseats = nseats;
    rack_same = nrack == R.nrack && !memcmp(rack, R.rack, (size_t)nrack);
    table_same = nn == R.nsets;
    for (i = 0; i < nn && table_same; i++)
        table_same = ns[i].kind == R.sets[i].kind && ns[i].changed == R.sets[i].changed && keys_eq(&ns[i].s, &R.sets[i].s);
    if (!rack_same) R.npick = 0;
    if (!table_same) { R.sel_k = 0; R.sel_p = 0; R.sel_set = 0; }
    /* a new turn: the steps and the keyboard's aim start over, so a stray Enter does nothing */
    if (turn != R.last_turn) { R.steps = 0; R.armed = 0; R.last_turn = turn; R.cursor = -1; R.aimed = 0; }
    if (!rack_same || !table_same) R.version++;
    /* work out which set is which */
    for (i = 0; i < nn; i++) keys[i] = ns[i].s;
    same = R.tr.on && !R.tr.bad && R.tr.n == nn;
    for (i = 0; i < nn && same; i++) same = keys_eq(&R.tr.sets[i], &keys[i]);
    if (same) memcpy(nids, R.tr.ids, sizeof nids[0] * (size_t)nn);
    else match(R.known, R.known_ids, R.nknown, keys, nn, nids);
    changed_ids = nn != R.nsets;
    for (i = 0; i < nn && !changed_ids; i++) changed_ids = nids[i] != R.ids[i] || !keys_eq(&keys[i], &R.sets[i].s);
    for (i = 0; i < R.ngone; i++) if (in_list(nids, nn, R.gone_sets[i].id)) {
        memmove(&R.gone_sets[i], &R.gone_sets[i + 1], sizeof R.gone_sets[0] * (size_t)(R.ngone - i - 1));
        R.ngone--; i--;
    }
    memcpy(R.ids, nids, sizeof nids[0] * (size_t)nn);
    memcpy(R.known, keys, sizeof keys[0] * (size_t)nn);
    memcpy(R.known_ids, nids, sizeof nids[0] * (size_t)nn);
    R.nknown = nn;
    R.tr.on = 1; R.tr.bad = 0; R.tr.n = nn; R.tr.step_seat = -1; R.tr.step_src = -1;
    memcpy(R.tr.sets, keys, sizeof keys[0] * (size_t)nn);
    memcpy(R.tr.ids, nids, sizeof nids[0] * (size_t)nn);
    memcpy(R.sets, ns, sizeof ns[0] * (size_t)nn);
    R.nsets = nn;
    memcpy(R.rack, rack, (size_t)nrack);
    R.nrack = nrack;
    R.turn = turn;
    R.has_tp = has_tp; R.tp_n = tp_n; R.tp_pts = tp_pts; R.tp_code = tp_code;
    sort_rack();
    pos_gc();
    if (changed_ids || !table_same) { R.place_dirty = 1; R.layout_rev++; }
    tb_redraw();
}

static void rt_event(const char *text, int quiet) {
    s_words w;
    const char *k;
    if (quiet) return;
    track(text);
    s_split(&w, text);
    k = s_word(&w, 0);
    if ((s_eq(k, "PUT") || s_eq(k, "MOVE") || s_eq(k, "MERGE") || s_eq(k, "SPLIT")) && (int)s_num(s_word(&w, 1)) != me()) tb_sound(PF_SND_TILE);
    if (s_eq(k, "NEXT")) { R.steps = 0; R.armed = 0; }
    tb_redraw();
}

/* writes the tiles of a token ("R7B7K7") in words */
static void token_words(const char *s, char *out, int size) {
    int len, code, n = 0;
    char w[16];
    out[0] = 0;
    while (*s && (code = tile_parse(s, &len)) >= 0) {
        tile_word(code, w, sizeof w);
        if (n++) s_cat(out, ", ", size);
        s_cat(out, w, size);
        s += len;
    }
}
static const char *into(const char *t, char *buf, int size) {
    if (s_eq(t, "n") || s_eq(t, "N")) s_cpy(buf, "a new set", size); else s_fmt(buf, size, "set %s", t);
    return buf;
}
static int rt_describe(const char *text, char *out, int size) {
    s_words w;
    const char *k;
    char a[80], b[24], c[24];
    int i;
    s_split(&w, text);
    k = s_word(&w, 0);
#define NM(i) tb_name((int)s_num(s_word(&w, i)))
    if (s_eq(k, "DEAL")) s_fmt(out, size, "The deal gives each player %s tiles, and %s are left in the pool", s_word(&w, 1), s_word(&w, 2));
    else if (s_eq(k, "PUT")) { token_words(s_word(&w, 2), a, sizeof a); s_fmt(out, size, "%s puts %s into %s", NM(1), a, into(s_word(&w, 3), b, sizeof b)); }
    else if (s_eq(k, "MOVE")) { token_words(s_word(&w, 3), a, sizeof a); s_fmt(out, size, "%s moves %s from set %s to %s", NM(1), a, s_word(&w, 2), into(s_word(&w, 4), b, sizeof b)); }
    else if (s_eq(k, "BACK")) { token_words(s_word(&w, 3), a, sizeof a); s_fmt(out, size, "%s takes %s back from set %s", NM(1), a, s_word(&w, 2)); }
    else if (s_eq(k, "MERGE")) s_fmt(out, size, "%s joins set %s onto set %s", NM(1), s_word(&w, 2), s_word(&w, 3));
    else if (s_eq(k, "SPLIT")) s_fmt(out, size, "%s splits set %s before its tile %s", NM(1), s_word(&w, 2), s_word(&w, 3));
    else if (s_eq(k, "RESET")) s_fmt(out, size, "%s starts the turn over", NM(1));
    else if (s_eq(k, "UNDO")) s_fmt(out, size, "%s takes a step back", NM(1));
    else if (s_eq(k, "MELD")) s_fmt(out, size, "%s makes the first meld with %s points", NM(1), s_word(&w, 2));
    else if (s_eq(k, "DONE")) s_fmt(out, size, "%s plays %s and ends the turn", NM(1), plural((int)s_num(s_word(&w, 2)), "tile", "tiles", c, sizeof c));
    else if (s_eq(k, "UNDONE")) {
        const char *r = s_word(&w, 2);
        const char *why = s_eq(r, "none") ? "no tile was played from the rack" : s_eq(r, "sets") ? "a set was not valid" :
                          s_eq(r, "meld") ? "the first meld was under 30 points" : s_eq(r, "joker") ? "a joker was taken without its tile from the rack" : "the turn was not ready";
        s_fmt(out, size, "%s's turn does not count because %s, so it is taken back", NM(1), why);
    } else if (s_eq(k, "DRAW")) s_fmt(out, size, "%s draws a tile, and %s are left in the pool", NM(1), s_word(&w, 2));
    else if (s_eq(k, "PASS")) s_fmt(out, size, "%s passes because the pool is empty", NM(1));
    else if (s_eq(k, "OUT")) s_fmt(out, size, "%s has played every tile", NM(1));
    else if (s_eq(k, "END") && (s_eq(s_word(&w, 1), "win") || s_eq(s_word(&w, 1), "draw"))) {
        int win = s_eq(s_word(&w, 1), "win"), first = win ? 3 : 2;
        if (win) s_fmt(out, size, "Game over: %s wins.", NM(2)); else s_cpy(out, "Game over: a draw.", size);
        for (i = first; i < w.n; i++) {
            s_fmt(a, sizeof a, i == first ? " %s scores %s" : i == w.n - 1 ? " and %s %s" : ", %s %s", tb_name(i - first), w.w[i]);
            s_cat(out, a, size);
        }
        if (w.n > first) s_cat(out, ".", size);
    } else if (s_eq(k, "SET") || s_eq(k, "DEL") || s_eq(k, "NEXT")) { out[0] = 0; return 1; }
    else return 0;
#undef NM
    return 1;
}

/* ---- the words ------------------------------------------------------------------------------------------------ */
/* writes the line over the actions, which says how the turn stands */
static void standing(char *out, int size) {
    char t[40];
    int i;
    out[0] = 0;
    if (!R.started || tb_over()) return;
    if (!mine()) {
        if (R.turn >= 0 && R.has_tp && R.tp_n) s_fmt(out, size, "%s has played %s from the rack so far.", tb_name(R.turn), plural(R.tp_n, "tile", "tiles", t, sizeof t));
        return;
    }
    if (!R.has_tp || R.tp_code == TP_NONE) {
        if (staged()) s_cpy(out, "You have not played a tile from your rack this turn.", size);
        else s_cpy(out, R.pool ? "Play tiles from your rack, or draw a tile." : "Play tiles from your rack, or pass.", size);
        return;
    }
    switch (R.tp_code) {
    case TP_OK:
        s_fmt(out, size, "Press Done to play your %s", plural(R.tp_n, "tile", "tiles", t, sizeof t));
        if (R.tp_pts >= 0) { s_fmt(t, sizeof t, " and make your first meld of %d points", R.tp_pts); s_cat(out, t, size); }
        s_cat(out, ".", size);
        break;
    case TP_SETS:
        for (i = 0; i < R.nsets && R.sets[i].kind != 'x'; i++) {}
        if (i < R.nsets) s_fmt(out, size, "Set %d is not a valid set.", R.sets[i].k); else s_cpy(out, "A set is not valid.", size);
        if (R.tp_pts >= 0) { s_fmt(t, sizeof t, " Your first meld is %d of 30 points.", R.tp_pts); s_cat(out, t, size); }
        break;
    case TP_MELD: s_fmt(out, size, "Your first meld is %d of 30 points.", R.tp_pts < 0 ? 0 : R.tp_pts); break;
    default: s_cpy(out, "A joker you took from the table needs its tile from your rack.", size); break;
    }
}
static void set_words(const set_t *s, char *out, int size) {
    char t[240];
    s_fmt(out, size, "Set %d is %s: ", s->k, s->kind == 'r' ? "a run" : s->kind == 'g' ? "a group" : "not a valid set");
    words_of(&s->s, t, sizeof t);
    s_cat(out, t, size);
    s_cat(out, ".", size);
    if (s->changed) s_cat(out, " It is new or changed this turn.", size);
    if (locked(s) && !tb_over()) s_cat(out, " It is locked until your first meld.", size);
}
static void rt_status(char *out, int size) {
    char t[300];
    int i;
    out[0] = 0;
    if (!R.started) { s_cpy(out, "Waiting for players.", size); return; }
    standing(out, size);
    if (me() >= 0) {
        s_cat(out, out[0] ? " Your rack: " : "Your rack: ", size);
        for (i = 0; i < R.nrack; i++) {
            char w[16];
            tile_word(R.shown[i], w, sizeof w);
            if (i) s_cat(out, ", ", size);
            s_cat(out, w, size);
        }
        s_cat(out, R.nrack ? "." : "empty.", size);
    }
    if (!R.nsets) s_cat(out, " The table is empty.", size);
    for (i = 0; i < R.nsets; i++) { set_words(&R.sets[i], t, sizeof t); s_cat(out, " ", size); s_cat(out, t, size); }
    s_fmt(t, sizeof t, " The pool has %d.", R.pool);
    s_cat(out, t, size);
    for (i = 0; i < R.nseats; i++) {
        char p[24];
        if (i == me()) continue;
        s_fmt(t, sizeof t, " %s has %s%s%s.", tb_name(i), plural(R.counts[i], "tile", "tiles", p, sizeof p),
              R.melded[i] ? " and has made the first meld" : "", R.gone[i] ? " but has left the game" : "");
        s_cat(out, t, size);
    }
}
static void rt_hint(char *out, int size) {
    out[0] = 0;
    if (!R.started) return;
    if (ready()) s_cpy(out, "Press Done to play your turn", size);
    else if (R.has_tp && R.tp_code == TP_MELD) s_fmt(out, size, "Your first meld is %d of 30 points", R.tp_pts < 0 ? 0 : R.tp_pts);
    else if (R.has_tp && R.tp_code == TP_SETS) s_cpy(out, "Make every set valid", size);
    else if (R.has_tp && R.tp_code == TP_JOKER) s_cpy(out, "Play the joker's tile from your rack", size);
    else if (staged()) s_cpy(out, "Play a tile from your rack", size);
    else s_cpy(out, R.pool ? "Your turn. Play tiles or draw." : "Your turn. Play tiles or pass.", size);
}

/* ---- the layout ------------------------------------------------------------------------------------------------ */
static void chip_texts(lchip *out, int *n) {
    int i, over = tb_over();
    s_fmt(out[0].text, sizeof out[0].text, "Pool %d", R.pool); out[0].seat = -1;
    *n = 1;
    for (i = 0; i < R.nseats && i < 4; i++) {
        lchip *c = &out[(*n)++];
        s_fmt(c->text, sizeof c->text, "%s%s %d%s%s", R.turn == i && !over ? TX_PLAY " " : "", tb_name(i), R.counts[i],
              R.melded[i] ? " " TX_CHECK : "", R.gone[i] ? " (left)" : "");
        c->seat = i;
    }
}
/* With flow, the sets lie in rows in table order and wrap. That layout is only measured, since it gives the board's
 * size at the smallest zoom. Otherwise each set lies at its own place on the grid. The head and the rack are W wide
 * either way. */
static void build(float W, int flow, layout_t *o, float minH) {
    float maxX = W - PADX, x = PADX, y = 0.12f, top, nw = TW * 2 + GX;
    float chipX = maxX - ZOOMBAR / ((R.vw > 10 ? R.vw : 900) / (W + 0.3f));      /* the zoom buttons lie over the head's right end */
    int i, j;
    o->W = W; o->BW = W; o->nsets = 0; o->ntiles = 0; o->has_tray = 0; o->has_result = 0;
    chip_texts(o->chips, &o->nchips);
    for (i = 0; i < o->nchips; i++) {
        lchip *c = &o->chips[i];
        float w = (float)strlen(c->text) * CHIPTEXT * 0.6f + 0.5f;
        if (x > PADX && x + w > chipX) { x = PADX; y += CHIP + 0.1f; }
        c->x = x + w / 2; c->y = y + CHIP / 2; c->w = w;
        x += w + 0.14f;
    }
    o->head = y + CHIP + 0.14f;
    if (tb_over()) {
        o->has_result = 1;
        o->res_y = o->head + 0.05f; o->res_h = 0.95f + 0.5f * R.nseats;
        o->head += o->res_h + 0.2f;
    }
    top = o->head + LABEL;
    o->top = top;
    if (flow) {
        x = PADX; y = top;
        for (i = 0; i < R.nsets; i++) {
            int n = R.sets[i].s.n;
            float sw = n * STEP - GX, sx = x;
            if (x > PADX && x + (sw < maxX - PADX ? sw : maxX - PADX) > maxX) { x = PADX; y += RH; sx = x; }
            for (j = 0; j < n; j++) { if (sx + TW > maxX + 0.01f && sx > PADX) { y += RH; sx = PADX; } sx += STEP; }
            x = sx - GX + SETGAP;
        }
        if (x > PADX && x + nw > maxX) { x = PADX; y += RH; }
        o->table_end = y + TH + MATBOT;
    } else {
        static place_t list[MAXSETS];
        int nc = cols(W), maxr = 0, zc, zr;
        for (i = 0; i < R.nsets; i++) {
            int p = pos_find(R.ids[i]), n = R.sets[i].s.n;
            lset *s = &o->sets[o->nsets++];
            s->k = R.sets[i].k; s->idx = i; s->id = R.ids[i]; s->c = p >= 0 ? R.pos[p].c : 0; s->r = p >= 0 ? R.pos[p].r : 0; s->n = n;
            s->x0 = PADX + s->c * HS; s->x1 = s->x0 + n * STEP - GX; s->y = top + s->r * RH;
            for (j = 0; j < n && o->ntiles < TILES; j++) {
                ltile *t = &o->tiles[o->ntiles++];
                memset(t, 0, sizeof *t);
                t->code = R.sets[i].s.t[j]; t->where = 0; t->k = s->k; t->p = j + 1;
                t->x = s->x0 + j * STEP + TW / 2; t->y = s->y + TH / 2;
            }
            list[i].id = s->id; list[i].c = s->c; list[i].r = s->r; list[i].n = n;
            if (s->r > maxr) maxr = s->r;
            if (s->x1 + MATPAD + PADX > o->BW) o->BW = s->x1 + MATPAD + PADX;
        }
        /* the place for a new set is the first free place for two tiles */
        reading(list, R.nsets, 2, nc, &zc, &zr);
        o->zone_c = zc; o->zone_r = zr;
        if (zr > maxr) maxr = zr;
        x = PADX + zc * HS;
        o->nz_x = x + nw / 2; o->nz_y = top + zr * RH + TH / 2; o->nz_w = nw; o->nz_h = TH;
        y = top + maxr * RH;
        o->table_end = y + TH + MATBOT;
    }
    y += TH + ROWGAP + 0.1f;
    if (me() >= 0) {
        int per = (int)floor((W - 2 * PADX - 2 * TRAYPAD + GX) / STEP), rows, cl;
        float trayh, left;
        if (per < 1) per = 1;
        rows = (R.nrack + per - 1) / per;
        if (rows < 1) rows = 1;
        o->rlabel_y = y + RLABEL / 2; y += RLABEL;
        trayh = rows * (TH + 0.12f) - 0.12f + 2 * TRAYPAD;
        o->has_tray = 1;
        o->tray_x = W / 2; o->tray_y = y + trayh / 2; o->tray_w = W - 2 * PADX + 0.1f; o->tray_h = trayh;
        cl = per < (R.nrack ? R.nrack : 1) ? per : (R.nrack ? R.nrack : 1);
        left = W / 2 - (cl * STEP - GX) / 2;
        if (!flow) for (i = 0; i < R.nrack && o->ntiles < TILES; i++) {
            ltile *t = &o->tiles[o->ntiles++];
            int row = i / per, col = i % per;
            memset(t, 0, sizeof *t);
            t->code = R.shown[i]; t->where = 1; t->i = i; t->k = 0;
            t->x = left + col * STEP + TW / 2; t->y = y + TRAYPAD + row * (TH + 0.12f) + TH / 2;
        }
        y += trayh + 0.2f;
    }
    o->H = y + 0.05f;
    /* a room taller than the table needs is table too: the rack lies at its bottom and the sets have the room above */
    if (minH > o->H) {
        float d = minH - o->H;
        for (i = 0; i < o->ntiles; i++) if (o->tiles[i].where == 1) o->tiles[i].y += d;
        o->rlabel_y += d; o->tray_y += d; o->H = minH;
    }
}
/* Tiles that moved since the last layout glide from where they were (the same face, the nearest place), and a tile
 * that was nowhere drops in. */
static void flip(layout_t *o) {
    double now = pf_now_ms();
    int changed = R.anim_version != R.version, i, j;
    static int taken[TILES];
    R.anim_version = R.version;
    if (changed && tb_motion() && nprev) {
        memset(taken, 0, sizeof taken);
        for (i = 0; i < o->ntiles; i++) {
            ltile *t = &o->tiles[i];
            int bi = -1;
            float bd = 1e9f;
            for (j = 0; j < nprev; j++) {
                float d;
                if (taken[j] || prev[j].code != t->code) continue;
                d = (float)sqrt((prev[j].x - t->x) * (prev[j].x - t->x) + (prev[j].y - t->y) * (prev[j].y - t->y)) +
                    (prev[j].where == t->where && prev[j].k == t->k ? 0 : 0.01f);
                if (d < bd) { bd = d; bi = j; }
            }
            if (bi >= 0) {
                taken[bi] = 1;
                if (bd > 0.05f) { t->anim = 1; t->fx = prev[bi].x; t->fy = prev[bi].y; t->fz = 0.25f; t->t0 = now; t->dur = 300; }
            } else { t->anim = 1; t->fx = t->x; t->fy = t->y - 0.6f; t->fz = 1.6f; t->t0 = now; t->dur = 380; }
        }
    }
    memcpy(prev, o->tiles, sizeof prev[0] * (size_t)o->ntiles);
    nprev = o->ntiles;
}
/* The room the board has, in points: what the table gave it, which is all there is between the other parts of the
 * screen. The layout and the zoom both follow its shape. */
static void room(float *cw, float *ch) {
    *cw = R.vw > 10 ? R.vw : 900; *ch = R.vh > 10 ? R.vh : 700;
}
static layout_t *lay(void) {
    char key[400];
    float cw, ch, W, best_sc = -1, best_w = 10, best_h = 0, cur_sc = -1, cur_h = 0, minw;
    int i;
    room(&cw, &ch);
    s_fmt(key, sizeof key, "%d:%d:%d:%d:%d:%d:%d:%d:%d:%d", R.version, R.sort_number, (int)cw, (int)ch, me(), R.nsets, R.nrack, tb_over(), R.layout_rev, R.started);
    chip_texts(scratch.chips, &scratch.nchips);
    for (i = 0; i < scratch.nchips; i++) { s_cat(key, "|", sizeof key); s_cat(key, scratch.chips[i].text, sizeof key); }
    if (R.have_layout && s_eq(key, R.lay_key)) return &L;
    s_cpy(R.lay_key, key, sizeof R.lay_key);
    /* find the width that shows the tiles largest with the sets in rows, which is the smallest zoom */
    minw = cw < 560 ? 5.4f : 10;
    for (W = minw; W <= 34.001f; W += 0.5f) {
        float sc;
        build(W, 1, &scratch, 0);
        sc = cw / (W + 0.3f) < ch / (scratch.H + 0.3f) ? cw / (W + 0.3f) : ch / (scratch.H + 0.3f);
        if (sc > best_sc) { best_sc = sc; best_w = W; best_h = scratch.H; }
        if (fabs(W - R.cur_w) < 0.01f) { cur_sc = sc; cur_h = scratch.H; }
    }
    /* keep the width unless another shows much more */
    if (cur_sc > best_sc * 0.94f) { best_w = R.cur_w; best_h = cur_h; }
    R.cur_w = best_w;
    if (R.vw > 10) ensure_placed(cols(best_w));      /* the sets are placed once the room is known, for the shape it has */
    {
        float s0 = cw / (best_w + 0.3f) < ch / (best_h + 0.3f) ? cw / (best_w + 0.3f) : ch / (best_h + 0.3f);
        build(best_w, 0, &L, ch / s0 - 0.3f);
    }
    L.Hf = best_h;
    flip(&L);
    R.have_layout = 1;
    return &L;
}

/* ---- the zoom ------------------------------------------------------------------------------------------------------
 * The smallest zoom is the size the board had with its sets in rows (min_s). By default the zoom shows the whole
 * board when it fits at that size or larger (fit_s), and otherwise stays at min_s from the board's left and bottom
 * edges (your rack), with the rest a pan away. */
typedef struct { float s, cx, cy, cw, ch, min_s, fit_s, home, max, wx, wy, ww, wh; int all; } cam_t;
static void clamp_c(const layout_t *o, float w, float h, float *cx, float *cy) {
    float P = 0.15f;
    *cx = w >= o->BW + 2 * P ? o->BW / 2 : clampf(*cx, w / 2 - P, o->BW + P - w / 2);
    *cy = h >= o->H + 2 * P ? o->H / 2 : clampf(*cy, h / 2 - P, o->H + P - h / 2);
}
static cam_t cam(void) {
    layout_t *o = lay();
    cam_t z;
    float w, h, a, b;
    room(&z.cw, &z.ch);
    a = z.cw / (o->W + 0.3f); b = z.ch / (o->Hf + 0.3f); z.min_s = a < b ? a : b;
    a = z.cw / (o->BW + 0.3f); b = z.ch / (o->H + 0.3f); z.fit_s = a < b ? a : b;
    z.home = z.min_s > z.fit_s ? z.min_s : z.fit_s;
    z.max = z.home * ZOOMMAX;
    if (R.zoom.on) { z.s = clampf(R.zoom.s, z.home, z.max); z.cx = R.zoom.cx; z.cy = R.zoom.cy; }
    else { z.s = z.home; z.cx = -0.15f + z.cw / z.s / 2; z.cy = o->H + 0.15f - z.ch / z.s / 2; }
    w = z.cw / z.s; h = z.ch / z.s;
    clamp_c(o, w, h, &z.cx, &z.cy);
    z.wx = z.cx - w / 2; z.wy = z.cy - h / 2; z.ww = w; z.wh = h;
    z.all = w >= o->BW + 0.3f - 1e-4f && h >= o->H + 0.3f - 1e-4f;
    return z;
}
static void set_zoom(const cam_t *z, float s, float cx, float cy) {
    s = clampf(s, z->home, z->max);
    if (s <= z->home * 1.001f && z->fit_s >= z->min_s) R.zoom.on = 0;    /* back at the default, the zoom follows the board again */
    else { clamp_c(lay(), z->cw / s, z->ch / s, &cx, &cy); R.zoom.on = 1; R.zoom.s = s; R.zoom.cx = cx; R.zoom.cy = cy; }
    tb_redraw();
}
/* zooms by f about a point of the board's rectangle, in points from its top left, or about the middle when fx < 0 */
static void zoom_by(float f, float fx, float fy, int say) {
    cam_t z = cam(), z2;
    float s, bx, by;
    char m[40];
    if (fx < 0) { fx = z.cw / 2; fy = z.ch / 2; }
    s = clampf(z.s * f, z.home, z.max);
    bx = z.cx + (fx - z.cw / 2) / z.s; by = z.cy + (fy - z.ch / 2) / z.s;
    set_zoom(&z, s, bx - (fx - z.cw / 2) / s, by - (fy - z.ch / 2) / s);
    if (say) { z2 = cam(); s_fmt(m, sizeof m, "Zoom %d%%.", (int)(z2.s / z.min_s * 100 + 0.5f)); tb_say(m); }
}
static void fit(void) { R.zoom.on = 0; tb_redraw(); tb_say("The whole table."); }
static int pan_by(float dx, float dy) {
    cam_t z = cam();
    if (z.all) return 0;
    set_zoom(&z, z.s, z.cx + dx / z.s, z.cy + dy / z.s);
    return 1;
}
/* keeps a place in the window, panning as little as it takes */
static void reveal(float x, float y, float mx, float my) {
    cam_t z = cam();
    float cx = z.cx, cy = z.cy;
    if (z.all) return;
    if (x < z.wx + mx) cx -= z.wx + mx - x; else if (x > z.wx + z.ww - mx) cx += x - (z.wx + z.ww - mx);
    if (y < z.wy + my) cy -= z.wy + my - y; else if (y > z.wy + z.wh - my) cy += y - (z.wy + z.wh - my);
    if (cx != z.cx || cy != z.cy) { clamp_c(lay(), z.ww, z.wh, &cx, &cy); R.zoom.on = 1; R.zoom.s = z.s; R.zoom.cx = cx; R.zoom.cy = cy; tb_redraw(); }
}

/* ---- what is under the pointer ---------------------------------------------------------------------------------- */
static int in_box(float px, float py, float cx, float cy, float w, float h) { return fabs(px - cx) <= w / 2 && fabs(py - cy) <= h / 2; }
static int on_mat(float px, float py, const lset *s) { return px >= s->x0 - MATPAD && px <= s->x1 + MATPAD && py >= s->y - GRIP && py <= s->y + TH + MATBOT; }
static const lset *set_at(const layout_t *o, int k) { int i; for (i = 0; i < o->nsets; i++) if (o->sets[i].k == k) return &o->sets[i]; return 0; }
static const ltile *table_tile(const layout_t *o, int k, int p) {
    int i;
    for (i = 0; i < o->ntiles; i++) if (o->tiles[i].where == 0 && o->tiles[i].k == k && o->tiles[i].p == p) return &o->tiles[i];
    return 0;
}
/* The split mark sits under the gap before a picked table tile, when that tile is not the first of its set. */
static int split_mark(const layout_t *o, float *x, float *y) {
    const ltile *t;
    if (!R.sel_k || R.sel_p < 2 || !mine()) return 0;
    t = table_tile(o, R.sel_k, R.sel_p);
    if (!t) return 0;
    *x = t->x - STEP / 2; *y = t->y + TH / 2 + 0.2f;
    return 1;
}
static hit_t hit(float px, float py) {
    layout_t *o = lay();
    hit_t h;
    float sx, sy;
    int i;
    memset(&h, 0, sizeof h);
    h.x = px; h.y = py;
    if (split_mark(o, &sx, &sy) && in_box(px, py, sx, sy, 0.9f, 0.44f)) { h.type = H_SPLIT; return h; }
    for (i = 0; i < o->ntiles; i++) if (o->tiles[i].where == 1 && in_box(px, py, o->tiles[i].x, o->tiles[i].y, STEP, TH + 0.12f)) { h.type = H_RACK; h.i = o->tiles[i].i; return h; }
    if (o->has_tray && in_box(px, py, o->tray_x, o->tray_y, o->tray_w, o->tray_h + RLABEL)) { h.type = H_TRAY; return h; }
    for (i = 0; i < o->ntiles; i++) if (o->tiles[i].where == 0 && in_box(px, py, o->tiles[i].x, o->tiles[i].y, STEP, TH + 0.1f)) { h.type = H_TILE; h.k = o->tiles[i].k; h.p = o->tiles[i].p; return h; }
    for (i = 0; i < o->nsets; i++) if (on_mat(px, py, &o->sets[i])) { h.type = H_SET; h.k = o->sets[i].k; return h; }
    if (in_box(px, py, o->nz_x, o->nz_y, o->nz_w + 0.1f, o->nz_h + 0.1f)) { h.type = H_NEW; return h; }
    if (py >= o->top - GRIP && py <= o->table_end && px >= 0 && px <= o->BW + 1) { h.type = H_TABLE; return h; }
    return h;
}
/* gives the grid place where tiles dropped at (x, y) start a new set */
static void cell_at(const layout_t *o, float x, float y, int *c, int *r) {
    *c = (int)floor((x - PADX - TW / 2) / HS + 0.5f);
    if (*c < 0) *c = 0;
    *r = (int)floor((y - o->top + GRIP + ROWGAP / 2) / RH);
    if (*r < 0) *r = 0;
    if (*r > MAXR) *r = MAXR;
}

/* ---- steps -------------------------------------------------------------------------------------------------- */
static void sent(const char *final) {
    R.busy = 0;
    if (s_starts(final, "OK")) {
        char m[220];
        R.steps++; R.armed = 0;
        clear_sel();
        tb_sound(PF_SND_TILE);
        if (R.what[0]) {
            s_fmt(m, sizeof m, s_eq(final, "OK done") ? "%s. The turn is ready to count. Press D or Done to play it." : "%s.", R.what);
            tb_say(m);
        }
    } else R.pending.on = 0;
    tb_redraw();
}
/* sends a step; with has_at, a new set goes at (c, r) */
static void send(const char *tok, const char *what, int has_at, int c, int r) {
    if (!mine()) { tb_toast(tb_over() ? "The game is over." : "Wait for your turn.", 0); return; }
    if (R.busy) return;
    R.busy = 1;
    if (has_at) { R.pending.on = 1; R.pending.c = c; R.pending.r = r; R.pending.at = pf_now_ms(); }
    s_cpy(R.what, what, sizeof R.what);
    tb_mov(tok, sent);
}
static int picked_tiles(tiles_t *t) {
    int i;
    t->n = 0;
    for (i = 0; i < R.npick && t->n < MAXT; i++) if (R.pick[i] >= 0 && R.pick[i] < R.nrack) t->t[t->n++] = R.shown[R.pick[i]];
    return t->n;
}
/* puts the picked rack tiles into set target, or into a new set when target is 0 */
static void put(int target, int has_at, int c, int r) {
    tiles_t t;
    char tok[64], tt[4], words[200], what[240];
    int i;
    if (!picked_tiles(&t)) { tb_toast("Pick tiles on your rack first.", 0); return; }
    if (R.npick > MAXT) { tb_toast("A set holds at most 13 tiles.", 0); return; }
    tok[0] = 0;
    for (i = 0; i < t.n; i++) { tile_text(t.t[i], tt); s_cat(tok, tt, sizeof tok); }
    if (target) { s_fmt(tt, sizeof tt, "%d", target); s_cat(tok, "-", sizeof tok); s_cat(tok, tt, sizeof tok); } else s_cat(tok, "-n", sizeof tok);
    words_of(&t, words, sizeof words);
    if (target) s_fmt(what, sizeof what, "Put %s into set %d", words, target); else s_fmt(what, sizeof what, "Put %s into a new set", words);
    if (!target && !has_at) { c = lay()->zone_c; r = lay()->zone_r; }
    send(tok, what, !target, c, r);
}
/* moves the picked table tile to set target, to a new set when it is 0, or to the rack when it is -1 */
static void move_tile(int target, int has_at, int c, int r) {
    set_t *s = set_of(R.sel_k);
    char tok[24], w[16], what[120];
    if (!s || R.sel_p < 1 || R.sel_p > s->s.n) return;
    tile_word(s->s.t[R.sel_p - 1], w, sizeof w);
    if (target > 0) { s_fmt(tok, sizeof tok, "%d.%d-%d", R.sel_k, R.sel_p, target); s_fmt(what, sizeof what, "Moved %s to set %d", w, target); }
    else if (target == 0) { s_fmt(tok, sizeof tok, "%d.%d-n", R.sel_k, R.sel_p); s_fmt(what, sizeof what, "Moved %s to a new set", w); }
    else { s_fmt(tok, sizeof tok, "%d.%d-r", R.sel_k, R.sel_p); s_fmt(what, sizeof what, "Moved %s back to your rack", w); }
    if (target == 0 && !has_at) { c = lay()->zone_c; r = lay()->zone_r; }
    send(tok, what, target == 0, c, r);
}
static void split(void) {
    set_t *s = set_of(R.sel_k);
    char tok[16], w[16], what[80];
    if (!s) { tb_toast("Pick the tile to split before.", 0); return; }
    if (R.sel_p < 2) { tb_toast("Pick a tile after the first, and the set is split before it.", 0); return; }
    tile_word(s->s.t[R.sel_p - 1], w, sizeof w);
    s_fmt(tok, sizeof tok, "%d/%d", R.sel_k, R.sel_p);
    s_fmt(what, sizeof what, "Split set %d before %s", R.sel_k, w);
    send(tok, what, 0, 0, 0);
}
static void merge(int a, int b) {
    char tok[16], what[60];
    s_fmt(tok, sizeof tok, "%d-%d", a, b);
    s_fmt(what, sizeof what, "Joined set %d onto set %d", a, b);
    send(tok, what, 0, 0, 0);
}
static void undo(void) {
    if (!mine()) { tb_toast("Wait for your turn.", 0); return; }
    if (R.steps > 0) R.steps--;
    clear_sel();
    tb_und();
}
static void reset(void) { send("reset", "Started the turn over", 0, 0, 0); }
/* Done, from the button (by_key 0), from D (1), or from Shift and D (2). D ends only a turn that
 * is ready to count, so a stray key never draws a tile, passes or takes a turn back. Shift and D do that, as the
 * button does, and taking a staged turn back needs a second press. */
static void done(int by_key) {
    char m[200], line[120];
    if (!mine()) { tb_toast("Wait for your turn.", 0); return; }
    standing(line, sizeof line);
    if (by_key == 1 && !ready()) {
        if (staged()) s_fmt(m, sizeof m, "This turn does not count as it stands. %s To take it all back and %s, press Shift and D.", line, R.pool ? "draw a tile" : "pass");
        else s_fmt(m, sizeof m, "You have played nothing this turn. To %s, press Shift and D.", R.pool ? "draw a tile" : "pass");
        tb_toast(m, 0);
        return;
    }
    if (!ready() && staged() && pf_now_ms() - R.armed > 5000) {
        R.armed = pf_now_ms();
        s_fmt(m, sizeof m, "This turn does not count as it stands. %s Press %s again to take it all back and %s.", line, by_key == 2 ? "Shift and D" : "Done",
              R.pool ? "draw a tile" : "pass");
        tb_toast(m, 0);
        return;
    }
    R.armed = 0;
    clear_sel();
    tb_end();
}
static void set_sort(int number) {
    R.sort_number = number;
    pf_store_set("rtsort", number ? "number" : "color");
    R.npick = 0;
    sort_rack();
    R.version++;
    tb_say(number ? "Rack sorted by number." : "Rack sorted by color.");
    tb_redraw();
}
static int is_picked(int i) { int k; for (k = 0; k < R.npick; k++) if (R.pick[k] == i) return k; return -1; }
static void toggle_rack(int i) {
    int at = is_picked(i);
    char w[16], m[80], p[24];
    R.sel_k = 0; R.sel_p = 0; R.sel_set = 0;
    if (at >= 0) { memmove(&R.pick[at], &R.pick[at + 1], sizeof R.pick[0] * (size_t)(R.npick - at - 1)); R.npick--; }
    else if (R.npick < RACKMAX) R.pick[R.npick++] = i;
    tile_word(R.shown[i], w, sizeof w);
    s_fmt(m, sizeof m, "%s %s. %s picked.", at >= 0 ? "Put down" : "Picked", w, plural(R.npick, "tile", "tiles", p, sizeof p));
    tb_say(m);
}
static void say_tile_picked(int k, int p, int more) {
    set_t *s = set_of(k);
    char w[16], m[200];
    if (!s || p < 1 || p > s->s.n) return;
    tile_word(s->s.t[p - 1], w, sizeof w);
    if (more) s_fmt(m, sizeof m, "Picked %s in set %d. Choose a set, a new set or your rack%s.", w, k, p > 1 ? ", or split before it" : "");
    else s_fmt(m, sizeof m, "Picked %s in set %d.", w, k);
    tb_say(m);
}
/* acts on a click, or on Enter at the keyboard's frame, over what h names */
static void click(const hit_t *h) {
    switch (h->type) {
    case H_NONE: case H_TABLE: clear_sel(); return;
    case H_SPLIT: split(); return;
    case H_RACK: if (R.sel_k) move_tile(-1, 0, 0, 0); else toggle_rack(h->i); return;
    case H_TRAY: if (R.sel_k) move_tile(-1, 0, 0, 0); else clear_sel(); return;
    case H_NEW:
        if (R.npick) put(0, 0, 0, 0); else if (R.sel_k) move_tile(0, 0, 0, 0);
        else tb_toast("Pick tiles on your rack, or a tile on the table, then the new set.", 0);
        return;
    case H_TILE:
        if (R.npick) { put(h->k, 0, 0, 0); return; }
        if (R.sel_k) {
            if (R.sel_k == h->k && R.sel_p == h->p) { R.sel_k = 0; R.sel_p = 0; tb_say("Put down."); }
            else if (R.sel_k != h->k) move_tile(h->k, 0, 0, 0);
            else { R.sel_p = h->p; say_tile_picked(h->k, h->p, 0); }
            return;
        }
        if (R.sel_set) { if (R.sel_set == h->k) R.sel_set = 0; else merge(R.sel_set, h->k); return; }
        R.sel_k = h->k; R.sel_p = h->p;
        say_tile_picked(h->k, h->p, 1);
        return;
    case H_SET:
        if (R.npick) { put(h->k, 0, 0, 0); return; }
        if (R.sel_k) { if (R.sel_k != h->k) move_tile(h->k, 0, 0, 0); else { R.sel_k = 0; R.sel_p = 0; } return; }
        if (R.sel_set) { if (R.sel_set == h->k) R.sel_set = 0; else merge(R.sel_set, h->k); return; }
        R.sel_set = h->k;
        {
            char m[160];
            s_fmt(m, sizeof m, "Picked set %d. Choose the set to join it onto, or move it with Shift and the arrow keys.", h->k);
            tb_say(m);
        }
        return;
    }
}
/* Tiles dragged and let go over h go into a set, into a new set, or back to the rack. Let go over a free part of
 * the table, they start a new set in that place. */
static void drop(int type, int k, int p, int i, const hit_t *h) {
    int target, has_at = 0, c = 0, r = 0;
    if (h->type == H_TILE || h->type == H_SET) target = h->k;
    else if (h->type == H_NEW || h->type == H_TABLE) target = 0;
    else if (h->type == H_RACK || h->type == H_TRAY) target = -1;
    else return;
    if (h->type == H_TABLE) { cell_at(lay(), h->x, h->y, &c, &r); has_at = 1; }
    if (type == H_RACK) {
        if (is_picked(i) < 0) { R.npick = 1; R.pick[0] = i; R.sel_k = 0; R.sel_p = 0; R.sel_set = 0; }
        if (target != -1) put(target, has_at, c, r);
    } else if (type == H_TILE) {
        if (target == k) return;
        R.sel_k = k; R.sel_p = p; R.npick = 0; R.sel_set = 0;
        move_tile(target, has_at, c, r);
    }
}

/* ---- moving a set on the table: the player's own layout, and no step is sent ------------------------------------- */
/* finds where a dragged set would land, snapped to the grid, at most a row below the others and a set past them */
static int drag_cell(const lset **q, int *oc, int *orow) {
    static place_t list[MAXSETS];
    layout_t *o = lay();
    int n = 0, i, c, r, right = 0, lim;
    const lset *s = set_at(o, R.drag.k);
    if (!s) return 0;
    for (i = 0; i < o->nsets; i++) if (&o->sets[i] != s) {
        list[n].id = o->sets[i].id; list[n].c = o->sets[i].c; list[n].r = o->sets[i].r; list[n].n = o->sets[i].n;
        if (list[n].c + 2 * list[n].n + 1 > right) right = list[n].c + 2 * list[n].n + 1;
        n++;
    }
    c = (int)floor((R.drag.x - R.drag.ox - PADX) / HS + 0.5f);
    r = (int)floor((R.drag.y - R.drag.oy - o->top) / RH + 0.5f);
    lim = cols(o->W) - 2 * s->n;
    if (right > lim) lim = right;
    if (s->c > lim) lim = s->c;
    if (lim > MAXC) lim = MAXC;
    c = c < 0 ? 0 : c > lim ? lim : c;
    lim = rows_of(list, n, -1) > s->r ? rows_of(list, n, -1) : s->r;
    if (lim > MAXR) lim = MAXR;
    r = r < 0 ? 0 : r > lim ? lim : r;
    if (!fits(list, n, c, r, s->n, -1)) nearest(list, n, s->n, c, r, cols(o->W), 0, -1, &c, &r);
    *q = s; *oc = c; *orow = r;
    return 1;
}
static int move_set(const lset *q, int c, int r, int say) {
    char m[120];
    int k = q->k;
    if (c == q->c && r == q->r) return 0;
    pos_put(q->id, c, r, q->n);
    R.layout_rev++;
    save();
    tb_redraw();
    if (say) {
        s_fmt(m, sizeof m, "Set %d moved to row %d, %d%s tiles from the left.", k, r + 1, c / 2 + 1, c % 2 ? " and a half" : "");
        tb_say(m);
    }
    return 1;
}
/* Shift and an arrow key move a set a tile or a row further that way, past any set in the way. */
static void nudge_set(int k, int dc, int dr) {
    static place_t list[MAXSETS];
    layout_t *o = lay();
    const lset *q = set_at(o, k);
    int n = 0, i, last;
    char m[80];
    if (!q) return;
    for (i = 0; i < o->nsets; i++) if (&o->sets[i] != q) {
        list[n].id = o->sets[i].id; list[n].c = o->sets[i].c; list[n].r = o->sets[i].r; list[n].n = o->sets[i].n; n++;
    }
    last = rows_of(list, n, -1) > q->r ? rows_of(list, n, -1) : q->r;
    for (i = 1; i <= MAXC; i++) {
        int c = q->c + dc * i, r = q->r + dr * i;
        if (c < 0 || r < 0 || c > MAXC || r > last) { s_fmt(m, sizeof m, "Set %d cannot go further that way.", k); tb_say(m); return; }
        if (fits(list, n, c, r, q->n, -1)) {
            const lset *q2;
            move_set(q, c, r, 1);
            q2 = set_at(lay(), k);
            if (q2) reveal((q2->x0 + q2->x1) / 2, q2->y + TH / 2, (q2->x1 - q2->x0) / 2 + 0.4f < 2 ? (q2->x1 - q2->x0) / 2 + 0.4f : 2, 1);
            return;
        }
    }
}

/* ---- the pointer ---------------------------------------------------------------------------------------------- */
static void board_xy(float px, float py, float *x, float *y) { tb_at(px, py, 0, x, y); }
static int ptr_find(int id) { int i; for (i = 0; i < R.nptrs; i++) if (R.ptrs[i].id == id) return i; return -1; }
static void pointer_inner(int kind, float px, float py, int id, int touch, int mods) {
    float x, y;
    int at;
    (void)touch; (void)mods;
    board_xy(px, py, &x, &y);
    /* two fingers pinch to zoom about the point between them */
    at = ptr_find(id);
    if (kind == PN_DOWN && at < 0 && R.nptrs < 4) { at = R.nptrs++; R.ptrs[at].id = id; }
    if (at >= 0 && (kind == PN_DOWN || kind == PN_MOVE)) { R.ptrs[at].x = px - R.vx; R.ptrs[at].y = py - R.vy; }
    if (kind == PN_DOWN && R.nptrs == 2) {
        float dx = R.ptrs[0].x - R.ptrs[1].x, dy = R.ptrs[0].y - R.ptrs[1].y;
        cam_t z = cam();
        R.drag.on = 0; R.down.on = 0; R.pan.on = 0;
        R.pinch.on = 1; R.pinch.d = (float)sqrt(dx * dx + dy * dy); if (R.pinch.d < 10) R.pinch.d = 10;
        R.pinch.mx = (R.ptrs[0].x + R.ptrs[1].x) / 2; R.pinch.my = (R.ptrs[0].y + R.ptrs[1].y) / 2;
        R.pinch_s = z.s; R.pinch_cx = z.cx; R.pinch_cy = z.cy;
        tb_redraw();
        return;
    }
    if ((kind == PN_UP || kind == PN_CANCEL) && at >= 0) { R.ptrs[at] = R.ptrs[--R.nptrs]; }
    if (R.pinch.on) {
        if (kind == PN_MOVE && R.nptrs >= 2) {
            cam_t z = cam();
            float dx = R.ptrs[0].x - R.ptrs[1].x, dy = R.ptrs[0].y - R.ptrs[1].y, mx = (R.ptrs[0].x + R.ptrs[1].x) / 2, my = (R.ptrs[0].y + R.ptrs[1].y) / 2;
            float s = clampf(R.pinch_s * (float)sqrt(dx * dx + dy * dy) / R.pinch.d, z.home, z.max);
            float bx = R.pinch_cx + (R.pinch.mx - z.cw / 2) / R.pinch_s, by = R.pinch_cy + (R.pinch.my - z.ch / 2) / R.pinch_s;
            set_zoom(&z, s, bx - (mx - z.cw / 2) / s, by - (my - z.ch / 2) / s);
        }
        if (R.nptrs < 2 && (kind == PN_UP || kind == PN_CANCEL)) R.pinch.on = 0;
        return;
    }
    if (kind == PN_DOWN) {
        hit_t h = hit(x, y);
        R.kbd = 0;
        R.down.on = 1; R.down.h = h;
        if (h.type == H_RACK || h.type == H_TILE || h.type == H_SET) {
            R.drag.on = 1; R.drag.moved = 0; R.drag.type = h.type; R.drag.k = h.k; R.drag.p = h.p; R.drag.i = h.i;
            R.drag.x = R.drag.sx = x; R.drag.y = R.drag.sy = y;
            if (h.type == H_SET) { const lset *q = set_at(lay(), h.k); if (q) { R.drag.ox = x - q->x0; R.drag.oy = y - q->y; } }
        } else { R.pan.on = 1; R.pan.moving = 0; R.pan.x = px; R.pan.y = py; }
        tb_redraw();
        return;
    }
    if (kind == PN_MOVE) {
        if (R.pan.on) {
            float dx = px - R.pan.x, dy = py - R.pan.y;
            if (!R.pan.moving && dx * dx + dy * dy > 25) { R.pan.moving = 1; R.down.on = 0; }
            if (R.pan.moving) {
                cam_t z = cam();
                if (!z.all) set_zoom(&z, z.s, z.cx - dx / z.s, z.cy - dy / z.s);
                R.pan.x = px; R.pan.y = py;
            }
            return;
        }
        if (R.drag.on) {
            R.drag.x = x; R.drag.y = y;
            if (!R.drag.moved && (x - R.drag.sx) * (x - R.drag.sx) + (y - R.drag.sy) * (y - R.drag.sy) > 0.0625f) R.drag.moved = 1;
            if (R.drag.moved) {
                /* near the edge of a zoomed board, the board follows the drag */
                cam_t z = cam();
                float cx = px - R.vx, cy = py - R.vy, E = 36;
                float ex = cx < E ? cx - E : cx > z.cw - E ? cx - z.cw + E : 0, ey = cy < E ? cy - E : cy > z.ch - E ? cy - z.ch + E : 0;
                if ((ex != 0 || ey != 0) && !z.all) pan_by(ex * 0.4f, ey * 0.4f);
                tb_redraw();
            }
        }
        return;
    }
    if (kind == PN_UP) {
        int was_drag = R.drag.on && R.drag.moved, was_down = R.down.on, panned = R.pan.on && R.pan.moving;
        hit_t dh = R.down.h;
        R.down.on = 0; R.pan.on = 0;
        if (panned) { R.drag.on = 0; return; }
        if (was_drag) {
            if (R.drag.type == H_SET) { const lset *q; int c, r; if (drag_cell(&q, &c, &r)) move_set(q, c, r, 0); }
            else { hit_t h = hit(x, y); drop(R.drag.type, R.drag.k, R.drag.p, R.drag.i, &h); }
        } else if (was_down) click(&dh);
        R.drag.on = 0;
        tb_redraw();
        return;
    }
    if (kind == PN_LEAVE || kind == PN_CANCEL) {
        if (kind == PN_CANCEL) { R.pan.on = 0; R.pinch.on = 0; R.nptrs = 0; R.down.on = 0; }
        if (R.drag.on && (R.drag.moved || kind == PN_CANCEL)) { R.drag.on = 0; R.down.on = 0; tb_redraw(); }
    }
}
/* What the pointer shows: the closed hand while something is dragged or held in hand, the open hand over what can be
 * picked up and over a table that can be panned, and the arrow everywhere else. */
static void rt_pointer(int kind, float px, float py, int id, int touch, int mods) {
    float x, y;
    hit_t over;
    cam_t z;
    int held, panning;
    pointer_inner(kind, px, py, id, touch, mods);
    if (kind == PN_LEAVE || kind == PN_CANCEL) { tb_cursor(PF_CUR_DEFAULT); return; }
    held = R.npick || R.sel_k || R.sel_set;
    panning = R.pan.on && R.pan.moving;
    board_xy(px, py, &x, &y);
    over = hit(x, y);
    z = cam();
    if ((R.drag.on && R.drag.moved) || (panning && !z.all) || (held && !panning)) tb_cursor(PF_CUR_GRABBING);
    else if (over.type == H_RACK || over.type == H_TILE || over.type == H_SET) tb_cursor(PF_CUR_GRAB);
    else if ((over.type == H_TABLE || over.type == H_NONE || over.type == H_TRAY) && !z.all) tb_cursor(PF_CUR_GRAB);
    else tb_cursor(PF_CUR_DEFAULT);
}

/* ---- the keyboard: a frame over everything that can be picked ------------------------------------------------------ */
typedef struct { hit_t h; float x, y, w, hh; int box; float bx, by, bw, bh; } spot_t;
static spot_t spots[MAXSETS + TILES + 4];
static int nspots;
static void make_spots(void) {
    layout_t *o = lay();
    static int order[MAXSETS];
    int i, j, n = 0;
    float sx, sy;
    nspots = 0;
    for (i = 0; i < o->nsets; i++) order[n++] = i;
    /* put the sets in reading order, row by row and then left to right */
    for (i = 1; i < n; i++) {
        int t = order[i];
        for (j = i; j > 0 && (o->sets[order[j - 1]].r > o->sets[t].r || (o->sets[order[j - 1]].r == o->sets[t].r && o->sets[order[j - 1]].c > o->sets[t].c)); j--) order[j] = order[j - 1];
        order[j] = t;
    }
    for (i = 0; i < n; i++) {
        const lset *s = &o->sets[order[i]];
        spot_t *p = &spots[nspots++];
        memset(p, 0, sizeof *p);
        p->h.type = H_SET; p->h.k = s->k;
        p->x = s->x0 + 0.3f; p->y = s->y - GRIP / 2; p->w = 0.8f; p->hh = GRIP;
        p->box = 1; p->bx = (s->x0 + s->x1) / 2; p->by = s->y - GRIP + (GRIP + TH + MATBOT) / 2; p->bw = s->x1 - s->x0 + 2 * MATPAD; p->bh = GRIP + TH + MATBOT;
        for (j = 0; j < o->ntiles; j++) if (o->tiles[j].where == 0 && o->tiles[j].k == s->k && nspots < MAXSETS + TILES + 4) {
            p = &spots[nspots++];
            memset(p, 0, sizeof *p);
            p->h.type = H_TILE; p->h.k = s->k; p->h.p = o->tiles[j].p;
            p->x = o->tiles[j].x; p->y = o->tiles[j].y; p->w = TW; p->hh = TH;
        }
    }
    {
        spot_t *p = &spots[nspots++];
        memset(p, 0, sizeof *p);
        p->h.type = H_NEW; p->x = o->nz_x; p->y = o->nz_y; p->w = o->nz_w; p->hh = TH;
    }
    if (split_mark(o, &sx, &sy)) {
        spot_t *p = &spots[nspots++];
        memset(p, 0, sizeof *p);
        p->h.type = H_SPLIT; p->x = sx; p->y = sy; p->w = 0.9f; p->hh = 0.34f;
    }
    for (j = 0; j < o->ntiles; j++) if (o->tiles[j].where == 1 && nspots < MAXSETS + TILES + 4) {
        spot_t *p = &spots[nspots++];
        memset(p, 0, sizeof *p);
        p->h.type = H_RACK; p->h.i = o->tiles[j].i;
        p->x = o->tiles[j].x; p->y = o->tiles[j].y; p->w = TW; p->hh = TH;
    }
}
/* where things are on the surface, in points, for the tests: "rack i", "tile k p" for tile p of set k, "set k" at its grip,
 * "new" for the place of a new set and "free" for a place on the table where nothing is */
int rt_spots(char *out, int size) {
    int i, o = 0;
    float px, py, bx, by;
    layout_t *l = lay();
    out[0] = 0;
    if (!R.have_layout) return 0;
    make_spots();
    for (i = 0; i < nspots && o < size - 40; i++) {
        const hit_t *h = &spots[i].h;
        char name[40];
        if (h->type == H_RACK) s_fmt(name, sizeof name, "rack %d", h->i);
        else if (h->type == H_TILE) s_fmt(name, sizeof name, "tile %d %d", h->k, h->p);
        else if (h->type == H_SET) s_fmt(name, sizeof name, "set %d", h->k);
        else if (h->type == H_NEW) s_cpy(name, "new", sizeof name);
        else continue;
        gx_project(spots[i].x, spots[i].y, 0, &px, &py);
        o += s_fmt(out + o, size - o, "%s %d %d\n", name, (int)(px + 0.5f), (int)(py + 0.5f));
    }
    for (by = l->top; by < l->table_end; by += 0.25f) for (bx = 0.5f; bx < l->BW; bx += 0.25f) {
        hit_t h = hit(bx, by);
        if (h.type == H_TABLE && o < size - 40) {
            gx_project(bx, by, 0, &px, &py);
            o += s_fmt(out + o, size - o, "free %d %d\n", (int)(px + 0.5f), (int)(py + 0.5f));
            return o;
        }
    }
    return o;
}
static int first_rack_spot(void) {
    int i;
    for (i = 0; i < nspots; i++) if (spots[i].h.type == H_RACK) return i;
    return nspots - 1;
}
static void spot_name(const spot_t *s, char *out, int size) {
    const hit_t *h = &s->h;
    char w[16];
    out[0] = 0;
    if (h->type == H_SET) { set_t *st = set_of(h->k); if (st) set_words(st, out, size); }
    else if (h->type == H_TILE) {
        set_t *st = set_of(h->k);
        if (!st || h->p < 1 || h->p > st->s.n) return;
        tile_word(st->s.t[h->p - 1], w, sizeof w);
        s_fmt(out, size, "%s, tile %d of set %d%s", w, h->p, h->k, R.sel_k == h->k && R.sel_p == h->p ? ", picked" : "");
    } else if (h->type == H_NEW) s_cpy(out, "A new set", size);
    else if (h->type == H_SPLIT) s_cpy(out, "Split the set here", size);
    else if (h->type == H_RACK && h->i < R.nrack) {
        tile_word(R.shown[h->i], w, sizeof w);
        s_fmt(out, size, "%s on your rack%s", w, is_picked(h->i) >= 0 ? ", picked" : "");
    }
}
static int same_spot(const hit_t *a, const hit_t *b) { return a->type == b->type && a->k == b->k && a->p == b->p && a->i == b->i; }
static void cursor_to(int i) {
    char m[300];
    if (!nspots) return;
    R.cursor = i < 0 ? 0 : i >= nspots ? nspots - 1 : i;
    R.aimed = 1;
    spot_name(&spots[R.cursor], m, sizeof m);
    tb_say(m);
    reveal(spots[R.cursor].x, spots[R.cursor].y, 0.6f, 0.7f);
}
static int rt_key(int key, int mods) {
    int shift = mods & PN_SHIFT;
    spot_t c;
    if (mods & (PN_CTRL | PN_CMD | PN_ALT)) return 0;
    R.kbd = 1;
    /* + and - zoom about the middle, and 0 shows the whole table */
    if (key == '+' || key == '=') { zoom_by(1.25f, -1, -1, 1); return 1; }
    if (key == '-' || key == '_') { zoom_by(0.8f, -1, -1, 1); return 1; }
    if (key == '0') { fit(); return 1; }
    if (key == 'd' || key == 'D') { done(shift ? 2 : 1); return 1; }
    if (key == 'u' || key == 'U') { undo(); return 1; }
    if (key == 'o' || key == 'O') { set_sort(!R.sort_number); return 1; }
    if (key == 's' || key == 'S') { split(); return 1; }
    if (key == 'n' || key == 'N') {
        if (R.npick) put(0, 0, 0, 0); else if (R.sel_k) move_tile(0, 0, 0, 0); else tb_toast("Pick tiles first.", 0);
        return 1;
    }
    if (key == 'r' || key == 'R') {
        if (R.sel_k) move_tile(-1, 0, 0, 0); else tb_toast("Pick a tile on the table that you played this turn.", 0);
        return 1;
    }
    if (key == PN_K_ESC) {
        if (!R.npick && !R.sel_k && !R.sel_set) return 0;
        clear_sel(); tb_say("Nothing picked."); return 1;
    }
    make_spots();
    if (!nspots) return 0;
    if (R.cursor < 0 || R.cursor >= nspots) R.cursor = first_rack_spot();
    c = spots[R.cursor];
    if (shift && (key == PN_K_LEFT || key == PN_K_RIGHT || key == PN_K_UP || key == PN_K_DOWN)) {
        /* Shift and an arrow move the picked set, or the set at the frame, on the table */
        int k = R.sel_set ? R.sel_set : c.h.type == H_SET || c.h.type == H_TILE ? c.h.k : 0, i;
        if (!k) { tb_toast("Shift and the arrow keys move a set. Put the frame on one, or pick it.", 0); return 1; }
        nudge_set(k, key == PN_K_LEFT ? -2 : key == PN_K_RIGHT ? 2 : 0, key == PN_K_UP ? -1 : key == PN_K_DOWN ? 1 : 0);
        make_spots();
        for (i = 0; i < nspots; i++) if (same_spot(&spots[i].h, &c.h)) { R.cursor = i; break; }
        return 1;
    }
    switch (key) {
    case PN_K_LEFT: cursor_to(R.cursor - 1); return 1;
    case PN_K_RIGHT: cursor_to(R.cursor + 1); return 1;
    case PN_K_UP: case PN_K_DOWN: {
        int dir = key == PN_K_UP ? -1 : 1, best = -1, i;
        float bd = 1e9f;
        for (i = 0; i < nspots; i++) {
            float dy = (spots[i].y - c.y) * dir, d;
            if (dy < 0.4f) continue;
            d = dy * 3 + (float)fabs(spots[i].x - c.x);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) cursor_to(best); else cursor_to(R.cursor);
        return 1;
    }
    case PN_K_ENTER: case ' ':
        /* Enter and Space never end a turn: they pick or place only what the arrow keys reached during this turn */
        if (!R.aimed) { tb_say("Move the frame with the arrow keys first, then press Enter."); return 1; }
        click(&c.h);
        return 1;
    }
    return 0;
}

/* ---- the actions around the board ------------------------------------------------------------------------------- */
enum { A_DONE = 1, A_UNDO, A_RESET, A_NEW, A_SPLIT, A_BACK, A_CLEAR, A_SORT_C, A_SORT_N };
static int rt_actions(g_action *a, char *line, int size) {
    int n = 0, t = mine();
    standing(line, size);
    if (me() < 0 || tb_over() || !R.started) return 0;
    if (ready()) g_act(a, &n, A_DONE, "Done", GA_PRIMARY, t && !R.busy);
    else if (staged()) g_act(a, &n, A_DONE, "Done", GA_PLAIN, t && !R.busy);
    else g_act(a, &n, A_DONE, R.pool ? "Draw" : "Pass", GA_PLAIN, t && !R.busy);
    g_act(a, &n, A_UNDO, "Undo", GA_PLAIN, t && (R.steps > 0 || staged()));
    g_act(a, &n, A_RESET, "Reset", GA_PLAIN, t && staged());
    if (R.npick) g_act(a, &n, A_NEW, "New set", GA_PLAIN, t);
    else if (R.sel_k) {
        g_act(a, &n, A_NEW, "New set", GA_PLAIN, t);
        if (R.sel_p > 1) g_act(a, &n, A_SPLIT, "Split here", GA_PLAIN, t);
        g_act(a, &n, A_BACK, "Back to rack", GA_PLAIN, t);
    }
    if (R.npick || R.sel_k || R.sel_set) g_act(a, &n, A_CLEAR, "Put down", GA_PLAIN, 1);
    g_act(a, &n, A_SORT_C, "Sort by color", R.sort_number ? GA_PLAIN : GA_ON, 1);
    g_act(a, &n, A_SORT_N, "Sort by number", R.sort_number ? GA_ON : GA_PLAIN, 1);
    return n;
}
static void rt_act(int id) {
    switch (id) {
    case A_DONE: done(0); break;
    case A_UNDO: undo(); break;
    case A_RESET: reset(); break;
    case A_NEW: if (R.npick) put(0, 0, 0, 0); else if (R.sel_k) move_tile(0, 0, 0, 0); break;
    case A_SPLIT: split(); break;
    case A_BACK: move_tile(-1, 0, 0, 0); break;
    case A_CLEAR: clear_sel(); tb_say("Nothing picked."); break;
    case A_SORT_C: set_sort(0); break;
    case A_SORT_N: set_sort(1); break;
    }
    tb_redraw();
}

/* ---- the tiles' faces ------------------------------------------------------------------------------------------
 * A tile's face is the tile color with the number in its family's color, large and bold, so the color of the number
 * is the tile's color. The joker is a star in the ink, with no number. A locked set's tiles are dimmed with the
 * table's color. */
typedef struct { int code, dim; } face_t;
static face_t faces[NT][2];
static char face_keys[NT][2][40];
static unsigned pal_hash(const rt_pal *c) {
    unsigned h = 2166136261u, v[7];
    int i;
    v[0] = c->table; v[1] = c->tile; v[2] = c->ink; v[3] = c->r; v[4] = c->b; v[5] = c->k; v[6] = c->y;
    for (i = 0; i < 7; i++) { h ^= v[i]; h *= 16777619u; }
    return h & 0x7fffffff;
}
static void face_keys_for(const rt_pal *c) {
    unsigned h = pal_hash(c);
    int i, d;
    char t[4];
    if (h == R.pal_hash && face_keys[0][0][0]) return;
    R.pal_hash = h;
    for (i = 0; i < NT; i++) for (d = 0; d < 2; d++) {
        faces[i][d].code = i; faces[i][d].dim = d;
        tile_text(i, t);
        s_fmt(face_keys[i][d], sizeof face_keys[i][d], "rt%s%s%d", t, d ? "d" : "", (int)h);
    }
}
static void paint_face(pn_image *im, void *ctx) {
    const face_t *f = (const face_t *)ctx;
    const rt_pal *c = pal_rt();
    float w = (float)im->w, h = (float)im->h;
    pn_paint bg = pn_solid(c->tile, 1);
    pn_fill_rect(im, 0, 0, w, h, &bg);
    if (f->code == JOKER) {
        pn_path p;
        pn_paint ink = pn_solid(c->ink, 1);
        float cx = w / 2, cy = h * 0.5f, rr = (w < h ? w : h) * 0.4f;
        int i;
        pn_path_begin(&p);
        for (i = 0; i < 10; i++) {
            float a = -3.14159265f / 2 + i * 3.14159265f / 5, r = i % 2 ? rr * 0.42f : rr;
            pn_path_point(&p, cx + r * (float)cos(a), cy + r * (float)sin(a));
        }
        pn_path_close(&p);
        pn_fill(im, &p, &ink);
    } else {
        static const char *WIDE[4] = {"10", "11", "12", "13"};
        unsigned ink = f->code / 13 == 0 ? c->r : f->code / 13 == 1 ? c->b : f->code / 13 == 2 ? c->k : c->y;
        char n[4];
        /* every number takes the size that keeps the widest two-digit numbers clear of the edges */
        float px = h * 0.56f < w * 0.62f ? h * 0.56f : w * 0.62f, tw = 0;
        const tx_atlas *a = tx_atlas_for(px, 700);
        int i;
        if (a) for (i = 0; i < 4; i++) { float x = tx_width(a, WIDE[i], 2) * px / a->px; if (x > tw) tw = x; }
        if (tw > w * 0.8f) px *= w * 0.8f / tw;
        s_fmt(n, sizeof n, "%d", f->code % 13 + 1);
        tx_paint(im, n, w / 2, h * 0.53f, px, 700, ink, 1);
    }
    if (f->dim) { pn_paint d = pn_solid(c->table, 0.42f); pn_fill_rect(im, 0, 0, w, h, &d); }
}

/* ---- drawing ---------------------------------------------------------------------------------------------------- */
static void quad(g_scene *sc, float x, float y, float z, float w, float h, int shape, unsigned c, float alpha) {
    gx_item *it = g_item(sc, GX_QUAD);
    it->x = x; it->y = y; it->z = z; it->w = w; it->h = h; it->shape = shape; it->a = c; it->alpha = alpha;
}
static void text(g_scene *sc, float x, float y, float z, const char *s, float size, unsigned c, float alpha, int align, int weight) {
    gx_item *it = g_item(sc, GX_TEXT);
    it->x = x; it->y = y; it->z = z; it->text = s; it->size = size; it->a = c; it->alpha = alpha; it->align = align; it->weight = weight;
}
/* draws a thin edge round a box as four strips, since a frame quad would stretch its lines on a long mat */
static void edge(g_scene *sc, float x, float y, float w, float h, unsigned c, float alpha, float lw, float z) {
    quad(sc, x, y - h / 2 + lw / 2, z, w, lw, GX_RECT, c, alpha);
    quad(sc, x, y + h / 2 - lw / 2, z, w, lw, GX_RECT, c, alpha);
    quad(sc, x - w / 2 + lw / 2, y, z, lw, h - 2 * lw, GX_RECT, c, alpha);
    quad(sc, x + w / 2 - lw / 2, y, z, lw, h - 2 * lw, GX_RECT, c, alpha);
}
static void tile_item(g_scene *sc, int code, float x, float y, float z, int dim, int shadow) {
    gx_item *it;
    const rt_pal *c = pal_rt();
    if (shadow) { it = g_item(sc, GX_SHADOW); it->x = x; it->y = y; it->z = z; it->r = 0.42f; it->alpha = 0.35f; }
    it = g_item(sc, GX_TILE);
    it->x = x; it->y = y; it->z = z; it->w = TW; it->h = TH; it->d = 0.09f; it->a = c->tile;
    it->key = face_keys[code][dim ? 1 : 0]; it->paint = paint_face; it->ctx = &faces[code][dim ? 1 : 0];
}
/* draws a tile of the layout, gliding while it moves */
static void draw_tile(g_scene *sc, ltile *t, float sx, float sy, float z, int dim, double now) {
    float x = sx, y = sy, zz = z;
    if (t->anim) {
        float k = (float)((now - t->t0) / t->dur);
        if (k < 1) {
            float e = ease(k);
            R.animating = 1;
            x = t->fx + (sx - t->fx) * e; y = t->fy + (sy - t->fy) * e; zz += t->fz * (1 - e);
        } else t->anim = 0;
    }
    tile_item(sc, t->code, x, y, zz, dim, 1);
}
static void winner_line(char *out, int size) {
    const char *st = tb_common_of()->status, *p = strstr(st, "seat ");
    if (p && strstr(p, " wins")) { s_fmt(out, size, "%s wins", tb_name((int)s_num(p + 5))); return; }
    if (strstr(st, "draw") || strstr(st, "Draw")) { s_cpy(out, "A draw", size); return; }
    s_cpy(out, st[0] ? st : "the end", size);
}

static void rt_frame(double now, g_scene *sc) {
    static char texts[16][80];
    const rt_pal *c = pal_rt();
    layout_t *o;
    cam_t z;
    int i, j, over = tb_over(), my = me() >= 0, nt = 0;
    const lset *landing_q = 0;
    int landing = 0, lc = 0, lr = 0;
    hit_t over_h;
    float sx, sy;
    face_keys_for(c);
    o = lay();
    z = cam();
    R.animating = 0;
    sc->bg = BG;
    sc->view.w = o->W; sc->view.h = o->H > o->Hf ? o->H : o->Hf; sc->view.pad = 0.15f; sc->view.tilt = 3; sc->view.z = 0.3f; sc->top_room = 1; sc->fill = 1;
    sc->view.win = 1; sc->view.wx = z.wx; sc->view.wy = z.wy; sc->view.ww = z.ww; sc->view.wh = z.wh;
    /* the table is a slab in its color with a darker rim, and its edges are shaded */
    {
        gx_item *it = g_item(sc, GX_BOX);
        float x, y, r = 1.5f;
        it->x = o->BW / 2; it->y = o->H / 2; it->z = -0.31f; it->w = o->BW + 0.1f; it->h = o->H + 0.1f; it->d = 0.3f; it->r = 0.06f;
        it->a = gx_shade(c->table, -0.35f); it->spec = 0.02f;
        it = g_item(sc, GX_BOX);
        it->x = o->BW / 2; it->y = o->H / 2; it->z = -0.3f; it->w = o->BW; it->h = o->H; it->d = 0.3f; it->r = 0.03f;
        it->a = gx_shade(c->table, 0.06f); it->spec = 0.02f;
        for (x = 0; x <= o->BW + 0.01f; x += 0.8f) {
            it = g_item(sc, GX_SHADOW); it->x = x - 0.176f * r; it->y = -0.132f * r; it->r = r; it->alpha = 0.22f;
            it = g_item(sc, GX_SHADOW); it->x = x - 0.176f * r; it->y = o->H - 0.132f * r; it->r = r; it->alpha = 0.22f;
        }
        for (y = 0.8f; y < o->H - 0.01f; y += 0.8f) {
            it = g_item(sc, GX_SHADOW); it->x = -0.176f * r; it->y = y - 0.132f * r; it->r = r; it->alpha = 0.22f;
            it = g_item(sc, GX_SHADOW); it->x = o->BW - 0.176f * r; it->y = y - 0.132f * r; it->r = r; it->alpha = 0.22f;
        }
    }
    if (!R.started) {
        text(sc, o->W / 2, o->H / 2, 0, "Waiting for players", 0.7f, c->mark, 1, GX_CENTER, 600);
        return;
    }
    /* the head shows the pool and the tiles on each player's rack */
    for (i = 0; i < o->nchips; i++) {
        const lchip *ch = &o->chips[i];
        int turn = ch->seat == R.turn && !over;
        quad(sc, ch->x, ch->y, 0, ch->w, CHIP, GX_ROUND, turn ? ACCENT : c->mark, turn ? 0.3f : 0.08f);
        text(sc, ch->x, ch->y, 0, ch->text, CHIPTEXT, ch->seat >= 0 && ch->seat == me() ? ACCENT : c->mark, 1, GX_CENTER, 600);
    }
    memset(&over_h, 0, sizeof over_h);
    if (R.drag.on && R.drag.moved && R.drag.type != H_SET) over_h = hit(R.drag.x, R.drag.y);
    if (R.drag.on && R.drag.moved && R.drag.type == H_SET) landing = drag_cell(&landing_q, &lc, &lr);
    /* Each set lies on its mat with no words. A set that is not valid lies on a red mat with a red edge, one made or
     * changed this turn has a thin light edge, and a locked one's tiles are dimmed. A short bar at the top shows where
     * the mat is taken. */
    if (landing) {
        float lx0 = PADX + lc * HS, ly = o->top + lr * RH, lw = landing_q->x1 - landing_q->x0 + 2 * MATPAD, mh = GRIP + TH + MATBOT;
        quad(sc, lx0 - MATPAD + lw / 2, ly - GRIP + mh / 2, 0, lw, mh, GX_ROUND, ACCENT, 0.16f);
        edge(sc, lx0 - MATPAD + lw / 2, ly - GRIP + mh / 2, lw, mh, ACCENT, 0.5f, 0.03f, 0);
    }
    for (i = 0; i < o->nsets; i++) {
        const lset *s = &o->sets[i];
        const set_t *st = &R.sets[s->idx];
        int lk = locked(st) && !over, valid = st->kind != 'x', moving = landing && landing_q == s, hot;
        float dx = 0, dy = 0, lift = 0, mw = s->x1 - s->x0 + 2 * MATPAD, mh = GRIP + TH + MATBOT, mx, my2;
        if (moving) { dx = R.drag.x - R.drag.ox - s->x0; dy = R.drag.y - R.drag.oy - s->y; lift = 0.35f; }
        hot = R.sel_set == s->k || ((over_h.type == H_SET || over_h.type == H_TILE) && over_h.k == s->k && !(R.drag.type == H_TILE && R.drag.k == s->k));
        mx = (s->x0 + s->x1) / 2 + dx; my2 = s->y - GRIP + mh / 2 + dy;
        quad(sc, mx, my2, lift, mw, mh, GX_ROUND, hot ? ACCENT : !valid ? BAD : c->mark, hot ? 0.45f : !valid ? 0.3f : moving ? 0.16f : 0.08f);
        if (!valid) edge(sc, mx, my2, mw, mh, BAD, 0.85f, 0.045f, lift);
        else if (st->changed) edge(sc, mx, my2, mw, mh, ACCENT, 0.55f, 0.03f, lift);
        quad(sc, mx, s->y - GRIP / 2 + 0.02f + dy, lift, mw * 0.4f < 0.6f ? mw * 0.4f : 0.6f, 0.07f, GX_ROUND, c->mark, lk ? 0.14f : 0.3f);
        for (j = 0; j < o->ntiles; j++) {
            ltile *t = &o->tiles[j];
            int picked1;
            if (t->where != 0 || t->k != s->k) continue;
            picked1 = R.sel_k == t->k && R.sel_p == t->p;
            if (R.drag.on && R.drag.moved && R.drag.type == H_TILE && R.drag.k == t->k && R.drag.p == t->p) continue;
            if (picked1) quad(sc, t->x + dx, t->y + dy, lift, TW + 0.14f, TH + 0.14f, GX_ROUND, ACCENT, 0.85f);
            draw_tile(sc, t, t->x + dx, t->y + dy - (picked1 ? 0.1f : 0), lift + (picked1 ? 0.12f : 0), lk, now);
        }
    }
    /* on a zoomed or spread table, a small arrowhead at the window's edge points to each set out of the window */
    if (!z.all) {
        static float seen[MAXSETS][2];
        int nseen = 0;
        for (i = 0; i < o->nsets; i++) {
            const lset *s = &o->sets[i];
            float cy = s->y + TH / 2, cx = (s->x0 + s->x1) / 2, ax = 0, ay = 0;
            const char *side = 0;
            int k, dup = 0;
            if (s->x0 > z.wx + z.ww - 0.3f) { side = TX_PLAY; ax = z.wx + z.ww - 0.3f; ay = clampf(cy, z.wy + 0.5f, z.wy + z.wh - 0.5f); }
            else if (s->x1 < z.wx + 0.3f) { side = TX_LEFT; ax = z.wx + 0.3f; ay = clampf(cy, z.wy + 0.5f, z.wy + z.wh - 0.5f); }
            else if (cy - TH / 2 > z.wy + z.wh - 0.3f) { side = TX_DOWN; ay = z.wy + z.wh - 0.3f; ax = clampf(cx, z.wx + 0.5f, z.wx + z.ww - 0.5f); }
            else if (cy + TH / 2 < z.wy + 0.3f) { side = TX_UP; ay = z.wy + 0.3f; ax = clampf(cx, z.wx + 0.5f, z.wx + z.ww - 0.5f); }
            if (!side) continue;
            for (k = 0; k < nseen; k++) if (fabs(seen[k][0] - ax) < 0.25f && fabs(seen[k][1] - ay) < 0.25f) dup = 1;
            if (dup) continue;
            seen[nseen][0] = ax; seen[nseen][1] = ay; nseen++;
            text(sc, ax, ay, 0.3f, side, 0.36f, c->mark, 0.55f, GX_CENTER, 700);
        }
    }
    /* draw the place for a new set; tiles dragged over a free part of the table show where their new set would go */
    {
        int hot = (R.npick || R.sel_k) && mine();
        if (over_h.type == H_NEW) hot = 2;
        quad(sc, o->nz_x, o->nz_y, 0, o->nz_w, o->nz_h, GX_ROUND, hot ? ACCENT : c->mark, hot == 2 ? 0.5f : hot ? 0.25f : 0.08f);
        text(sc, o->nz_x, o->nz_y - 0.14f, 0, "+", 0.5f, hot ? ACCENT : c->mark, 0.85f, GX_CENTER, 700);
        text(sc, o->nz_x, o->nz_y + 0.24f, 0, "new set", 0.26f, hot ? ACCENT : c->mark, 0.85f, GX_CENTER, 600);
        if (over_h.type == H_TABLE && mine()) {
            int cc, cr;
            cell_at(o, over_h.x, over_h.y, &cc, &cr);
            quad(sc, PADX + cc * HS + TW / 2, o->top + cr * RH + TH / 2, 0, TW + 0.2f, TH + 0.2f, GX_ROUND, ACCENT, 0.3f);
        }
    }
    /* draw the split mark under the gap before a picked tile */
    if (split_mark(o, &sx, &sy)) {
        quad(sc, sx, sy, 0.02f, 0.9f, 0.34f, GX_ROUND, UI_LINE, 0.95f);
        text(sc, sx, sy, 0.03f, "split", 0.34f * 0.56f / 0.78f, UI_INK, 1, GX_CENTER, 600);
    }
    /* the rack is a flat tray */
    if (my && o->has_tray) {
        int trayhot = R.drag.on && R.drag.moved && R.drag.type == H_TILE && (over_h.type == H_RACK || over_h.type == H_TRAY);
        gx_item *it;
        if (R.nrack == 1) s_cpy(texts[nt], "Your last tile", sizeof texts[nt]);
        else s_fmt(texts[nt], sizeof texts[nt], "Your %d tiles", R.nrack);
        text(sc, PADX, o->rlabel_y, 0, texts[nt++], 0.3f, c->mark, 1, GX_LEFT, 600);
        it = g_item(sc, GX_BOX);
        it->x = o->tray_x; it->y = o->tray_y; it->w = o->tray_w; it->h = o->tray_h; it->d = 0.06f; it->r = 0.1f;
        it->a = trayhot ? gx_shade(c->tray, 0.2f) : c->tray; it->spec = 0.04f;
        for (j = 0; j < o->ntiles; j++) {
            ltile *t = &o->tiles[j];
            int on;
            if (t->where != 1) continue;
            on = is_picked(t->i) >= 0;
            if (R.drag.on && R.drag.moved && R.drag.type == H_RACK && (on || R.drag.i == t->i) && (is_picked(R.drag.i) >= 0 ? on : R.drag.i == t->i)) continue;
            if (on) quad(sc, t->x, t->y - 0.14f, 0.06f, TW + 0.14f, TH + 0.14f, GX_ROUND, ACCENT, 0.85f);
            draw_tile(sc, t, t->x, t->y - (on ? 0.14f : 0), 0.06f + (on ? 0.1f : 0), 0, now);
        }
    }
    /* draw the tiles being dragged */
    if (R.drag.on && R.drag.moved && R.drag.type != H_SET) {
        int codes[MAXT], n = 0;
        if (R.drag.type == H_RACK) {
            if (is_picked(R.drag.i) >= 0) { for (i = 0; i < R.npick && n < MAXT; i++) if (R.pick[i] < R.nrack) codes[n++] = R.shown[R.pick[i]]; }
            else if (R.drag.i < R.nrack) codes[n++] = R.shown[R.drag.i];
        } else {
            set_t *s = set_of(R.drag.k);
            if (s && R.drag.p >= 1 && R.drag.p <= s->s.n) codes[n++] = s->s.t[R.drag.p - 1];
        }
        for (i = 0; i < n; i++) {
            float x = R.drag.x + (i - (n - 1) / 2.0f) * STEP * 0.9f;
            gx_item *it = g_item(sc, GX_SHADOW);
            it->x = x + 0.2f; it->y = R.drag.y + 0.25f; it->r = 0.5f; it->alpha = 0.4f;
            tile_item(sc, codes[i], x, R.drag.y, 0.5f, 0, 0);
        }
    }
    /* draw the keyboard's frame while the board has the focus */
    if (R.kbd && tb_board_focused() && R.cursor >= 0) {
        make_spots();
        if (nspots) {
            const spot_t *cs = &spots[R.cursor < nspots ? R.cursor : nspots - 1];
            if (cs->box) edge(sc, cs->bx, cs->by, cs->bw + 0.1f, cs->bh + 0.1f, ACCENT, 0.95f, 0.06f, 0.3f);
            else quad(sc, cs->x, cs->y, 0.3f, cs->w + 0.18f, cs->hh + 0.18f, GX_FRAME, ACCENT, 0.95f);
        }
    }
    /* at the end, a band shows the result */
    if (over && o->has_result) {
        const tb_common *cm = tb_common_of();
        float bw = o->W - 2 * PADX < 9 ? o->W - 2 * PADX : 9;
        char wl[60];
        quad(sc, o->W / 2, o->res_y + o->res_h / 2, 0.01f, bw, o->res_h, GX_ROUND, 0x101317, 0.85f);
        winner_line(wl, sizeof wl);
        s_fmt(texts[nt], sizeof texts[nt], "Game over: %s", wl);
        text(sc, o->W / 2, o->res_y + 0.45f, 0.02f, texts[nt++], 0.44f, ACCENT, 1, GX_CENTER, 700);
        for (i = 0; i < R.nseats && nt < 16; i++) {
            char sc1[16], p[24];
            if (cm->has_score[i]) s_fmt(sc1, sizeof sc1, "%s%d", cm->score[i] > 0 ? "+" : "", cm->score[i]); else sc1[0] = 0;
            s_fmt(texts[nt], sizeof texts[nt], "%s  %s  (%s left)", tb_name(i), sc1, plural(R.counts[i], "tile", "tiles", p, sizeof p));
            text(sc, o->W / 2, o->res_y + 0.98f + i * 0.5f, 0.02f, texts[nt++], 0.32f, 0xffffff, 1, GX_CENTER, 600);
        }
    }
}

static int rt_animating(double now) {
    int i;
    (void)now;
    if (R.animating || (R.drag.on && R.drag.moved)) return 1;
    for (i = 0; i < L.ntiles; i++) if (L.tiles[i].anim) return 1;
    return 0;
}

/* The zoom's buttons are in a column at the board's right edge, from the top. The board's rectangle is kept for the zoom. */
static int rt_wheel(float x, float y, float dx, float dy, int mods) {
    if (!R.started) return 0;
    if (mods & (PN_CTRL | PN_CMD)) { zoom_by(dy < 0 ? 1.1f : 1 / 1.1f, x - R.vx, y - R.vy, 0); return 1; }
    return pan_by(dx, dy);
}

static void rt_overlay(float x, float y, float w, float h) {
    float s = ui_scale(), b = 44 * s, gap = 6 * s, bx = x + w - 6 * s - b, by = y + 6 * s;
    if (x != R.vx || y != R.vy || w != R.vw || h != R.vh) { R.vx = x; R.vy = y; R.vw = w; R.vh = h; tb_redraw(); }
    if (!R.started) return;
    if (ui_icon_button(ui_id("rtzoom", 2), bx, by, b, GX_I_PLUS, "Zoom in", 0)) zoom_by(1.25f, -1, -1, 1);
    by += b + gap;
    if (ui_icon_button(ui_id("rtzoom", 1), bx, by, b, GX_I_MINUS, "Zoom out", 0)) zoom_by(0.8f, -1, -1, 1);
    by += b + gap;
    if (ui_icon_button(ui_id("rtzoom", 3), bx, by, b, GX_I_FIT, "Show the whole table", 0)) fit();
}

static void rt_palette(void) { R.have_layout = 0; tb_redraw(); }

const game_def g_rummytile = {"rummytile/1", "Rummy Tile Classic", rt_open, rt_close, rt_view, rt_event, rt_describe, rt_frame, rt_animating,
                              rt_pointer, rt_key, rt_status, rt_hint, rt_actions, rt_act, 0, rt_overlay, rt_palette, rt_wheel, 0, 0, 0};
