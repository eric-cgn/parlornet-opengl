/* ParlorNet Play's core: Grid Words (gridwords/1, docs/types/gridwords-1.md in the server's repository). The board
 * is each table's own: its size, its center and its premium squares come from the server (BRD, CTR, PRM), and so do
 * the letters' values (TIL), so a ruleset an operator installs is drawn as it is. The board is in the player's
 * colors (Settings), and the rack lies under it.
 *
 * Drag tiles from the rack to the board, or press a tile and then a square, or press a square and type: the
 * letters come off the rack and the cursor moves on across or down. The space bar turns it, Backspace takes the
 * last tile back and Escape recalls them all. The server scores the tiles laid as they are laid (CHK), and the line
 * over the buttons shows the points and the words, or why the play would be refused. Play is a button of its own,
 * and Enter never plays the tiles. */
#include <math.h>
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "str.h"
#include "pal.h"
#include "game.h"

#define BB 0.55f                /* the border round the squares */
#define CELL 1.0f
#define GAP 0.45f
#define RACK_H 1.5f
#define TS 0.9f
#define SLOT 1.12f
#define PHONE_RACK 1.45f        /* on a tall screen the rack's tiles are this much larger, so that a finger can pick them */
#define MAXB 26                 /* the most squares a side: a column's name is one letter */
#define RACK 16

typedef struct { char c; int id; } rtile;                       /* '_' for a blank */
typedef struct { int x, y; char c; int blank, id; } laid;

static struct {
    int bw, bh, ctr[2], have_ctr;
    char prm[MAXB][MAXB][3];
    int til[26], have_til;
    char tiles[MAXB][MAXB];                                     /* played: the letter, lower case for a blank, 0 none */
    int have_rack, bag, turn;
    rtile order[RACK];
    int norder, next_id;
    laid pending[RACK];
    int npending;
    struct { int seat, x, y, len, pts; char d, word[24]; } last;
    int have_last;
    int play_seat;                  /* the seat of the latest PLAY event */
    /* the pointer and the keys */
    int cursor[2], across;
    int picked;                 /* a rack tile's id, or 0 */
    int held;                   /* the id of a tile laid on the board that was picked up again, or 0 */
    int hov;                    /* 1: a mouse is over the board while a tile is held, and the tile follows it */
    float hx, hy;               /* where, in board units */
    int exch[RACK + 1], exchanging;
    int dragging, drag_tile, drag_laid;
    float dx, dy, sx, sy;
    /* the server's score of the tiles laid */
    int chk_seq, preview_good, preview_pts, has_preview;
    char preview[120];
    /* tiles falling into place */
    double drop_at[MAXB][MAXB];
    float from[MAXB][MAXB][2];      /* where a flying tile comes from, in board units */
    int anim_now;
    int ask_x, ask_y, ask_id;
} G;

static float ease(float t) { return t < 0 ? 0 : t > 1 ? 1 : 1 - (1 - t) * (1 - t) * (1 - t); }
static float WB(void) { return G.bw * CELL + 2 * BB; }
static float HB(void) { return G.bh * CELL + 2 * BB; }
/* how much larger than the board's own tiles the rack's are: more on a tall screen, as far as the rack's tiles fit the board's width */
static float rack_k(void) {
    int n = G.norder + G.npending > 7 ? G.norder + G.npending : 7;
    float k = gx_h() > gx_w() * 1.1f ? PHONE_RACK : 1, lim = (G.bw * CELL + 2 * BB - 0.5f) / (n * SLOT);
    return k < lim ? k : lim < 1 ? 1 : lim;
}
static float rack_h(void) { return RACK_H * rack_k(); }
static float rack_y(void) { return HB() + GAP + rack_h() / 2; }
static float HALL(void) { return HB() + GAP + rack_h() + 0.1f; }
static float cell_x(int x) { return BB + (x - 0.5f) * CELL; }
static float cell_y(int y) { return BB + (y - 0.5f) * CELL; }
static float slot_x(int i, int n) { return WB() / 2 + (i - (n - 1) / 2.0f) * SLOT * rack_k(); }
static void sq_name(int x, int y, char *out) { s_fmt(out, 6, "%c%d", 'a' + x - 1, y); }
static int points(char c) { return c >= 'A' && c <= 'Z' ? G.til[c - 'A'] : c >= 'a' && c <= 'z' ? G.til[c - 'a'] : 0; }
static laid *pending_at(int x, int y) { int i; for (i = 0; i < G.npending; i++) if (G.pending[i].x == x && G.pending[i].y == y) return &G.pending[i]; return 0; }
static int on_board(int x, int y) { return x >= 1 && y >= 1 && x <= G.bw && y <= G.bh; }
static int is_free(int x, int y) { return on_board(x, y) && !G.tiles[y - 1][x - 1] && !pending_at(x, y); }

static void gw_open(void) { memset(&G, 0, sizeof G); G.across = 1; G.turn = -1; G.next_id = 1; }
static void gw_close(void) {}

/* ---- the server's score of the tiles laid (CHK) -------------------------------------------------------------- */
static char letter_at(int x, int y, int *blank) {
    laid *p;
    *blank = 0;
    if (!on_board(x, y)) return 0;
    if (G.tiles[y - 1][x - 1]) return s_upper(G.tiles[y - 1][x - 1]);
    p = pending_at(x, y);
    if (p) { *blank = p->blank; return p->c; }
    return 0;
}
/* the move the laid tiles make, "PLAY x y D WORD", or why there is none */
static int build(char *tok, int size, char *why, int wsize) {
    int i, d, lo, hi, fx = 0, fy = 0, all_row = 1, all_col = 1, o = 0;
    char word[80];
    if (!G.npending) { s_cpy(why, "Lay some tiles first.", wsize); return 0; }
    for (i = 1; i < G.npending; i++) { if (G.pending[i].y != G.pending[0].y) all_row = 0; if (G.pending[i].x != G.pending[0].x) all_col = 0; }
    if (G.npending == 1) {
        int x = G.pending[0].x, y = G.pending[0].y, b;
        d = letter_at(x - 1, y, &b) || letter_at(x + 1, y, &b) ? 'H' : letter_at(x, y - 1, &b) || letter_at(x, y + 1, &b) ? 'V' : G.across ? 'H' : 'V';
    } else if (all_row) d = 'H';
    else if (all_col) d = 'V';
    else { s_cpy(why, "The tiles must be in one row or one column.", wsize); return 0; }
    lo = 99; hi = 0;
    for (i = 0; i < G.npending; i++) {
        int v = d == 'H' ? G.pending[i].x : G.pending[i].y;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    if (d == 'H') fy = G.pending[0].y; else fx = G.pending[0].x;
    {
        int b;
        while (lo > 1 && (d == 'H' ? letter_at(lo - 1, fy, &b) : letter_at(fx, lo - 1, &b))) lo--;
        while (hi < (d == 'H' ? G.bw : G.bh) && (d == 'H' ? letter_at(hi + 1, fy, &b) : letter_at(fx, hi + 1, &b))) hi++;
    }
    for (i = lo; i <= hi && o < 76; i++) {
        int b;
        char c = d == 'H' ? letter_at(i, fy, &b) : letter_at(fx, i, &b);
        if (!c) { s_cpy(why, "The word has a gap in it.", wsize); return 0; }
        if (b) word[o++] = '_';
        word[o++] = c;
    }
    word[o] = 0;
    s_fmt(tok, size, "PLAY %d %d %c %s", d == 'H' ? lo : fx, d == 'H' ? fy : lo, d, word);
    return 1;
}
static void on_chk(void *ctx, const pn_reply *r) {
    s_words w;
    char info[120], words[100];
    int i;
    if (UNGEN(ctx) != G.chk_seq) return;
    G.has_preview = 1;
    if (pn_ok(r)) {
        /* OK, then the points and the words as one field */
        pn_field(r->final, 1, info, sizeof info);
        s_split_sp(&w, info);
        s_rest(&w, 1, words, sizeof words);
        for (i = 0; words[i]; i++) { words[i] = s_upper(words[i]); if (words[i] == ' ') words[i] = ','; }
        G.preview_good = 1; G.preview_pts = (int)s_num(s_word(&w, 0));
        s_fmt(G.preview, sizeof G.preview, "%d point%s: %s", G.preview_pts, G.preview_pts == 1 ? "" : "s", words);
        /* the words with a space after each comma */
        {
            char t[120];
            int k, o = 0;
            for (k = 0; G.preview[k] && o < 117; k++) { t[o++] = G.preview[k]; if (G.preview[k] == ',' ) t[o++] = ' '; }
            t[o] = 0;
            s_cpy(G.preview, t, sizeof G.preview);
        }
    } else { G.preview_good = 0; pn_err_text(r->final, G.preview, sizeof G.preview); }
    tb_redraw();
}
static void preview(void) {
    char tok[96];
    G.chk_seq++;
    G.has_preview = 0;
    if (!G.npending || tb_seat() < 0) return;
    if (!build(tok, sizeof tok, G.preview, sizeof G.preview)) { G.has_preview = 1; G.preview_good = 0; return; }
    tb_chk(tok, on_chk, GEN(G.chk_seq));
}

/* ---- the rack --------------------------------------------------------------------------------------------- */
static void set_rack(const char *r) {
    /* the player's order is kept for the letters still there; a tile laid stays laid while it is on the rack */
    char left[RACK + 1];
    rtile out[RACK];
    laid keep[RACK];
    int n = 0, i, k, nl, nk = 0;
    s_cpy(left, r, sizeof left);
    nl = (int)strlen(left);
    for (i = 0; i < G.norder + G.npending; i++) {
        char c = i < G.norder ? G.order[i].c : (G.pending[i - G.norder].blank ? '_' : G.pending[i - G.norder].c);
        int id = i < G.norder ? G.order[i].id : G.pending[i - G.norder].id;
        for (k = 0; k < nl && left[k] != c; k++) {}
        if (k == nl) continue;
        left[k] = left[--nl]; left[nl] = 0;
        if (i < G.norder) { out[n].c = c; out[n++].id = id; }
        else keep[nk++] = G.pending[i - G.norder];
    }
    for (k = 0; k < nl && n < RACK; k++) { out[n].c = left[k]; out[n++].id = G.next_id++; }
    memcpy(G.order, out, sizeof out[0] * n); G.norder = n;
    memcpy(G.pending, keep, sizeof keep[0] * nk); G.npending = nk;
}
static void unlay(int i, int at) {
    laid p = G.pending[i];
    rtile t;
    memmove(&G.pending[i], &G.pending[i + 1], sizeof G.pending[0] * (G.npending - i - 1));
    G.npending--;
    t.c = p.blank ? '_' : p.c; t.id = p.id;
    if (at < 0 || at > G.norder) at = G.norder;
    memmove(&G.order[at + 1], &G.order[at], sizeof G.order[0] * (G.norder - at));
    G.order[at] = t; G.norder++;
    preview();
    tb_redraw();
}
static void recall(void) { while (G.npending) unlay(G.npending - 1, -1); }
static int rack_index(int id) { int i; for (i = 0; i < G.norder; i++) if (G.order[i].id == id) return i; return -1; }
/* the laid tile that was picked up again, as an index into the ones laid, or -1 */
static int held_index(void) { int i; if (G.held) for (i = 0; i < G.npending; i++) if (G.pending[i].id == G.held) return i; return -1; }
static int holding(void) { return (G.picked && rack_index(G.picked) >= 0) || held_index() >= 0; }
static void lay_now(int idx, int x, int y, char letter) {
    rtile t = G.order[idx];
    laid *p = &G.pending[G.npending++];
    memmove(&G.order[idx], &G.order[idx + 1], sizeof G.order[0] * (G.norder - idx - 1));
    G.norder--;
    p->x = x; p->y = y; p->c = t.c == '_' ? letter : t.c; p->blank = t.c == '_'; p->id = t.id;
    tb_sound(PF_SND_TILE);
    preview();
    tb_redraw();
}
static void on_letter(char letter) {
    int idx = rack_index(G.ask_id);
    if (!letter || idx < 0 || !is_free(G.ask_x, G.ask_y)) return;
    lay_now(idx, G.ask_x, G.ask_y, letter);
}
static void lay(int id, int x, int y) {
    int idx = rack_index(id);
    if (idx < 0 || !is_free(x, y)) return;
    if (G.order[idx].c == '_') { G.ask_x = x; G.ask_y = y; G.ask_id = id; tb_ask_letter(on_letter); return; }
    lay_now(idx, x, y, 0);
}

/* ---- the view and the events ----------------------------------------------------------------------------- */
static void gw_view(int n, const char **lines) {
    int i, k, got_x = 0, got_prm = 0, got_til = 0;
    char rack[RACK + 1];
    int have_rack = 0;
    for (i = 0; i < n; i++) {
        s_words w;
        const char *t;
        s_split(&w, lines[i]);
        t = s_word(&w, 0);
        if (s_eq(t, "BRD")) {
            G.bw = (int)s_num(s_word(&w, 1)); G.bh = w.n > 2 ? (int)s_num(w.w[2]) : G.bw;
            if (G.bw > MAXB) G.bw = MAXB;
            if (G.bh > MAXB) G.bh = MAXB;
        } else if (s_eq(t, "CTR")) { G.ctr[0] = (int)s_num(s_word(&w, 1)); G.ctr[1] = (int)s_num(s_word(&w, 2)); G.have_ctr = 1; }
        else if (s_eq(t, "PRM")) {
            if (!got_prm) { memset(G.prm, 0, sizeof G.prm); got_prm = 1; }
            for (k = 2; k + 1 < w.n; k += 2) {
                int x = (int)s_num(w.w[k]), y = (int)s_num(w.w[k + 1]);
                if (x >= 1 && y >= 1 && x <= MAXB && y <= MAXB) s_cpy(G.prm[y - 1][x - 1], w.w[1], 3);
            }
        } else if (s_eq(t, "TIL") && w.n >= 3) {
            if (!got_til) { memset(G.til, 0, sizeof G.til); got_til = 1; G.have_til = 1; }
            if (w.w[1][0] >= 'A' && w.w[1][0] <= 'Z') G.til[w.w[1][0] - 'A'] = (int)s_num(w.w[2]);
        } else if (s_eq(t, "X")) {
            if (!got_x) { memset(G.tiles, 0, sizeof G.tiles); got_x = 1; }
            for (k = 1; k + 2 < w.n; k += 3) {
                int x = (int)s_num(w.w[k]), y = (int)s_num(w.w[k + 1]);
                if (x >= 1 && y >= 1 && x <= MAXB && y <= MAXB) G.tiles[y - 1][x - 1] = w.w[k + 2][0];
            }
        } else if (s_eq(t, "R")) { s_cpy(rack, s_eq(s_word(&w, 1), "-") ? "" : s_word(&w, 1), sizeof rack); have_rack = 1; }
        else if (s_eq(t, "BAG")) G.bag = (int)s_num(s_word(&w, 1));
        else if (s_eq(t, "W")) G.turn = (int)s_num(s_word(&w, 1));
        else if (s_eq(t, "LAST") && w.n >= 7) {
            G.have_last = 1;
            G.last.seat = (int)s_num(w.w[1]); G.last.x = (int)s_num(w.w[2]); G.last.y = (int)s_num(w.w[3]); G.last.d = w.w[4][0];
            s_cpy(G.last.word, w.w[5], sizeof G.last.word); G.last.pts = (int)s_num(w.w[6]);
            /* the word's length on the board: a blank is written _ before its letter */
            G.last.len = 0;
            for (k = 0; G.last.word[k]; k++) if (G.last.word[k] != '_') G.last.len++;
        }
    }
    if (!got_x && G.bw) { /* a view with no X: no tiles played yet */ }
    if (got_x || !G.npending) {
        /* a tile laid where one has now been played goes back */
        for (i = 0; i < G.npending; i++) if (G.tiles[G.pending[i].y - 1][G.pending[i].x - 1]) { memmove(&G.pending[i], &G.pending[i + 1], sizeof G.pending[0] * (G.npending - i - 1)); G.npending--; i--; }
    }
    if (have_rack) { G.have_rack = 1; set_rack(rack); }
    if (!G.cursor[0] && G.have_ctr) { G.cursor[0] = G.ctr[0]; G.cursor[1] = G.ctr[1]; }
    if (!G.cursor[0] && G.bw) { G.cursor[0] = (G.bw + 1) / 2; G.cursor[1] = (G.bh + 1) / 2; }
    preview();
}

/* A play's tiles fly to their squares one after another: from the rack when they are ours and from the top edge
 * when they are the other player's, 150 ms apart, each in 420, so seven tiles take under 1.5 seconds. The table waits
 * for them before it takes the view that follows, and a play that comes with many others waiting is not shown flying. */
#define FLY_GAP 150
#define FLY_MS 420
static int gw_event_ms(const char *text, int backlog) {
    s_words w;
    s_split(&w, text);
    if (!s_eq(s_word(&w, 0), "X") || !tb_motion() || backlog >= 3 || G.play_seat == tb_seat()) return 0;
    return ((w.n - 1) / 3 - 1) * FLY_GAP + FLY_MS;
}
static void gw_event(const char *text, int quiet) {
    s_words w;
    int k, n = 0;
    s_split(&w, text);
    if (s_eq(s_word(&w, 0), "PLAY")) {
        G.play_seat = (int)s_num(s_word(&w, 1));
        if (G.play_seat == tb_seat()) { G.npending = 0; G.has_preview = 0; }
    }
    if (s_eq(s_word(&w, 0), "X") && !quiet) {
        double now = pf_now_ms();
        int mine = G.play_seat == tb_seat(), fly = tb_motion() && tb_events_waiting() < 3;
        float sx = WB() / 2, sy = mine ? (tb_seat() >= 0 && G.have_rack ? HB() + rack_h() / 2 : HB()) : 0.4f;
        for (k = 1; k + 2 < w.n; k += 3, n++) {
            int x = (int)s_num(w.w[k]), y = (int)s_num(w.w[k + 1]);
            if (!on_board(x, y)) continue;
            G.tiles[y - 1][x - 1] = w.w[k + 2][0];      /* the tile is on the board at once, whatever the view says later */
            if (fly) { G.drop_at[y - 1][x - 1] = now + n * FLY_GAP; G.from[y - 1][x - 1][0] = sx; G.from[y - 1][x - 1][1] = sy; }
        }
        tb_sound(PF_SND_TILE);
        tb_redraw();
    }
}

static int gw_describe(const char *text, char *out, int size) {
    s_words w;
    const char *k;
    char sq[8];
    s_split(&w, text);
    k = s_word(&w, 0);
#define NM(i) tb_name((int)s_num(s_word(&w, i)))
    if (s_eq(k, "PLAY")) {
        sq_name((int)s_num(s_word(&w, 2)), (int)s_num(s_word(&w, 3)), sq);
        s_fmt(out, size, "%s plays %s at %s %s for %s", NM(1), s_word(&w, 5), sq, s_eq(s_word(&w, 4), "H") ? "across" : "down", s_word(&w, 6));
    } else if (s_eq(k, "EXCH")) s_fmt(out, size, "%s exchanges %s tile%s", NM(1), s_word(&w, 2), s_eq(s_word(&w, 2), "1") ? "" : "s");
    else if (s_eq(k, "PASS")) s_fmt(out, size, "%s passes", NM(1));
    else if (s_eq(k, "ADJ")) {
        if (w.n > 3 && !s_eq(w.w[3], "-")) s_fmt(out, size, "%s %s (%s left)", NM(1), s_word(&w, 2), w.w[3]);
        else s_fmt(out, size, "%s %s (went out)", NM(1), s_word(&w, 2));
    } else if (s_eq(k, "END")) {
        if (s_eq(s_word(&w, 1), "win")) s_fmt(out, size, "Game over: %s wins, %s", NM(2), s_word(&w, 3));
        else s_fmt(out, size, "Game over: a draw, %s", s_word(&w, 2));
    } else if (s_eq(k, "X") || s_eq(k, "DRAW")) { out[0] = 0; }
    else return 0;
#undef NM
    return 1;
}

/* ---- playing --------------------------------------------------------------------------------------------- */
static void played(const char *final) {
    if (s_starts(final, "OK")) { tb_sound(PF_SND_TILE); G.npending = 0; G.has_preview = 0; }
}
static void play(void) {
    char tok[96], why[100];
    if (!build(tok, sizeof tok, why, sizeof why)) { tb_toast(why, 0); return; }
    tb_mov(tok, played);
}
static void shuffle(void) {
    int i;
    static unsigned seed = 2166136261u;
    seed ^= (unsigned)pf_now_ms();
    for (i = G.norder - 1; i > 0; i--) {
        int j;
        rtile t;
        seed = seed * 1103515245u + 12345u;
        j = (int)((seed >> 8) % (unsigned)(i + 1));
        t = G.order[i]; G.order[i] = G.order[j]; G.order[j] = t;
    }
    tb_redraw();
}
static int exch_count(void) { int i, n = 0; for (i = 0; i < G.norder; i++) if (G.exch[i]) n++; return n; }
static void exchange(void) {
    char tok[40];
    int i, o = 5;
    s_cpy(tok, "EXCH ", sizeof tok);
    for (i = 0; i < G.norder && o < 38; i++) if (G.exch[i]) tok[o++] = G.order[i].c;
    tok[o] = 0;
    G.exchanging = 0;
    memset(G.exch, 0, sizeof G.exch);
    tb_mov(tok, 0);
}

/* ---- the pointer ----------------------------------------------------------------------------------------- */
static int square_at(float bx, float by, int *x, int *y) {
    *x = (int)floor((bx - BB) / CELL) + 1; *y = (int)floor((by - BB) / CELL) + 1;
    return on_board(*x, *y);
}
/* the rack tile under the point: its index, -2 for the rack's empty part, -1 off the rack */
static int rack_at(float bx, float by) {
    int i;
    if (fabs(by - rack_y()) > rack_h() / 2) return -1;
    for (i = 0; i < G.norder; i++) if (fabs(bx - slot_x(i, G.norder)) < SLOT * rack_k() / 2) return i;
    return -2;
}
static int insert_at(float bx) {
    int n = G.norder + 1, i;
    for (i = 0; i < n; i++) if (bx < slot_x(i, n)) return i;
    return n - 1;
}

/* what the pointer shows: a tile in hand is the closed hand, a tile that can be picked up is the open hand */
static void pointer_shape(float bx, float by) {
    int x, y, over = rack_at(bx, by) >= 0 || (square_at(bx, by, &x, &y) && pending_at(x, y));
    tb_cursor(G.dragging || holding() ? PF_CUR_GRABBING : over && !G.exchanging ? PF_CUR_GRAB : PF_CUR_DEFAULT);
}
static void put_back(void) {
    if (!holding()) return;
    G.picked = 0; G.held = 0;
    tb_say("Put back");
    tb_redraw();
}

static void gw_pointer(int kind, float px, float py, int id, int touch, int mods) {
    float bx, by;
    int x, y, ri;
    (void)id; (void)mods;
    tb_at(px, py, 0, &bx, &by);
    if (kind == PN_LEAVE) { G.hov = 0; tb_cursor(PF_CUR_DEFAULT); tb_redraw(); return; }
    if (kind == PN_DOWN) {
        if (G.exchanging) {
            ri = rack_at(bx, by);
            if (ri >= 0) G.exch[ri] = !G.exch[ri];
            tb_redraw();
            return;
        }
        ri = rack_at(bx, by);
        if (held_index() >= 0 && ri != -1) {
            /* a tile laid on the board, picked up again, goes back to the rack where it is put */
            int at = ri >= 0 ? ri : insert_at(bx), hi = held_index();
            G.held = 0; G.hov = 0;
            unlay(hi, at);
            pointer_shape(bx, by);
            return;
        }
        if (ri >= 0) { G.dragging = 1; G.drag_tile = G.order[ri].id; G.drag_laid = -1; G.dx = G.sx = bx; G.dy = G.sy = by; pointer_shape(bx, by); return; }
        if (square_at(bx, by, &x, &y)) {
            laid *p = pending_at(x, y);
            if (p) { G.dragging = 1; G.drag_tile = 0; G.drag_laid = (int)(p - G.pending); G.dx = G.sx = bx; G.dy = G.sy = by; pointer_shape(bx, by); return; }
            if (G.picked && is_free(x, y)) { int t = G.picked; G.picked = 0; G.hov = 0; lay(t, x, y); pointer_shape(bx, by); return; }
            if (held_index() >= 0 && is_free(x, y)) {
                laid *h = &G.pending[held_index()];
                h->x = x; h->y = y; G.held = 0; G.hov = 0;
                preview(); tb_redraw(); pointer_shape(bx, by);
                return;
            }
            if (holding()) { put_back(); pointer_shape(bx, by); return; }
            if (!G.tiles[y - 1][x - 1]) {
                if (G.cursor[0] == x && G.cursor[1] == y) G.across = !G.across;
                G.cursor[0] = x; G.cursor[1] = y;
                tb_redraw();
            }
        } else if (holding()) put_back();
        pointer_shape(bx, by);
    } else if (kind == PN_MOVE) {
        if (G.dragging) { tb_at(px, py, 0.6f, &G.dx, &G.dy); tb_redraw(); }
        else if (holding() && !touch) { tb_at(px, py, 0.6f, &G.hx, &G.hy); G.hov = 1; tb_redraw(); }
        pointer_shape(bx, by);
    } else if (kind == PN_UP && G.dragging) {
        float hx, hy, moved = (float)sqrt((bx - G.sx) * (bx - G.sx) + (by - G.sy) * (by - G.sy));
        int on;
        tb_at(px, py, 0.6f, &hx, &hy);
        on = square_at(hx, hy, &x, &y);
        G.dragging = 0;
        if (G.drag_tile) {
            int idx = rack_index(G.drag_tile);
            if (moved <= 0.25f) {
                char m[60];
                G.held = 0;
                G.picked = G.picked == G.drag_tile ? 0 : G.drag_tile;
                G.hov = 0;
                if (!touch && G.picked) { tb_at(px, py, 0.6f, &G.hx, &G.hy); G.hov = 1; }
                if (G.picked && idx >= 0) s_fmt(m, sizeof m, G.order[idx].c == '_' ? "Picked the blank. Press a square." : "Picked %c. Press a square.", G.order[idx].c);
                else s_cpy(m, "Put back", sizeof m);
                tb_say(m);
                tb_redraw();
                pointer_shape(bx, by);
                return;
            }
            G.picked = 0; G.hov = 0;
            if (on && is_free(x, y)) { lay(G.drag_tile, x, y); pointer_shape(bx, by); return; }
            if (rack_at(bx, by) != -1 && idx >= 0) {
                /* a tile moved along the rack */
                rtile t = G.order[idx];
                int at;
                memmove(&G.order[idx], &G.order[idx + 1], sizeof G.order[0] * (G.norder - idx - 1));
                G.norder--;
                at = insert_at(bx);
                if (at > G.norder) at = G.norder;
                memmove(&G.order[at + 1], &G.order[at], sizeof G.order[0] * (G.norder - at));
                G.order[at] = t; G.norder++;
            }
            tb_redraw();
        } else if (G.drag_laid >= 0 && G.drag_laid < G.npending) {
            if (moved <= 0.25f) {
                /* a press on a tile laid on the board picks it up again, and the next press puts it down */
                int tid = G.pending[G.drag_laid].id;
                G.picked = 0;
                G.held = G.held == tid ? 0 : tid;
                G.hov = 0;
                if (G.held) { if (!touch) { tb_at(px, py, 0.6f, &G.hx, &G.hy); G.hov = 1; } tb_say("Picked up. Press a square to place it, or the rack to take it back."); }
                else tb_say("Put down");
                tb_redraw();
                pointer_shape(bx, by);
                return;
            }
            G.held = 0; G.hov = 0;
            if (on && is_free(x, y)) { G.pending[G.drag_laid].x = x; G.pending[G.drag_laid].y = y; preview(); tb_redraw(); pointer_shape(bx, by); return; }
            if (rack_at(bx, by) != -1) { unlay(G.drag_laid, insert_at(bx)); pointer_shape(bx, by); return; }
            tb_redraw();
        }
        pointer_shape(bx, by);
    } else if (kind == PN_CANCEL) { G.dragging = 0; G.hov = 0; tb_cursor(PF_CUR_DEFAULT); tb_redraw(); }
}

/* ---- the keys ------------------------------------------------------------------------------------------- */
static void step_on(int *x, int *y, int back) {
    int dx = G.across ? 1 : 0, dy = G.across ? 0 : 1, s = back ? -1 : 1;
    do { *x += dx * s; *y += dy * s; } while (on_board(*x, *y) && G.tiles[*y - 1][*x - 1]);
    if (*x < 1) *x = 1;
    if (*y < 1) *y = 1;
    if (*x > G.bw) *x = G.bw;
    if (*y > G.bh) *y = G.bh;
}
static const char *meaning(const char *k) {
    return s_eq(k, "TW") ? "triple word" : s_eq(k, "DW") ? "double word" : s_eq(k, "TL") ? "triple letter" : s_eq(k, "DL") ? "double letter" : "";
}
static int gw_key(int key, int mods) {
    int dx = key == PN_K_LEFT ? -1 : key == PN_K_RIGHT ? 1 : 0, dy = key == PN_K_UP ? -1 : key == PN_K_DOWN ? 1 : 0;
    if (!G.bw) return 0;
    if (dx || dy) {
        char m[80], sq[8];
        int x = G.cursor[0] + dx, y = G.cursor[1] + dy;
        laid *p;
        if (x < 1) x = 1;
        if (y < 1) y = 1;
        if (x > G.bw) x = G.bw;
        if (y > G.bh) y = G.bh;
        G.cursor[0] = x; G.cursor[1] = y;
        sq_name(x, y, sq);
        p = pending_at(x, y);
        if (G.tiles[y - 1][x - 1]) s_fmt(m, sizeof m, "%s: %c", sq, s_upper(G.tiles[y - 1][x - 1]));
        else if (p) s_fmt(m, sizeof m, "%s: your %c", sq, p->c);
        else s_fmt(m, sizeof m, "%s: %s", sq, G.prm[y - 1][x - 1][0] ? meaning(G.prm[y - 1][x - 1]) : "empty");
        tb_say(m);
        return 1;
    }
    if (key == ' ') { G.across = !G.across; tb_say(G.across ? "Across" : "Down"); return 1; }
    /* Enter never plays the tiles, so a stray press can't end the turn: Play is a button of its own */
    if (key == PN_K_ENTER) { tb_say(G.npending && tb_my_turn() ? "To play these tiles, press Play." : "The space bar turns the cursor across or down."); return 1; }
    if (key == PN_K_ESC && holding()) { put_back(); G.hov = 0; return 1; }
    if (key == PN_K_ESC && G.npending) { recall(); return 1; }
    if (key == PN_K_BACK) {
        if (G.npending) { G.cursor[0] = G.pending[G.npending - 1].x; G.cursor[1] = G.pending[G.npending - 1].y; unlay(G.npending - 1, -1); }
        return 1;
    }
    if (((key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z')) && !(mods & (PN_CTRL | PN_CMD | PN_ALT)) && tb_seat() >= 0) {
        char c = s_upper((char)key);
        int x = G.cursor[0], y = G.cursor[1], i, use = -1;
        if (!is_free(x, y)) { step_on(&x, &y, 0); if (!is_free(x, y)) return 1; }
        for (i = 0; i < G.norder && use < 0; i++) if (G.order[i].c == c) use = i;
        for (i = 0; i < G.norder && use < 0; i++) if (G.order[i].c == '_') use = i;
        if (use < 0) { char m[40]; s_fmt(m, sizeof m, "There is no %c on your rack.", c); tb_toast(m, 0); return 1; }
        lay_now(use, x, y, c);
        step_on(&x, &y, 0);
        G.cursor[0] = x; G.cursor[1] = y;
        return 1;
    }
    return 0;
}

/* ---- the actions around the board ----------------------------------------------------------------------- */
enum { A_PLAY = 1, A_RECALL, A_SHUFFLE, A_EXCH, A_PASS, A_EXCH_GO, A_EXCH_CANCEL };
static int gw_actions(g_action *a, char *line, int size) {
    int n = 0, mine = tb_my_turn(), me = tb_seat();
    char t[64];
    line[0] = 0;
    if (G.has_preview && G.npending) s_cpy(line, G.preview, size);
    else {
        s_fmt(line, size, "Tiles in the bag: %d.", G.bag);
        if (G.have_last) { s_fmt(t, sizeof t, " Last: %s for %d.", G.last.word, G.last.pts); s_cat(line, t, size); }
    }
    if (me < 0 || tb_over()) return 0;
    if (G.exchanging) {
        s_cpy(line, "Press the tiles to put back, then Exchange.", size);
        s_fmt(t, sizeof t, "Exchange %d", exch_count());
        g_act(a, &n, A_EXCH_GO, t, GA_PRIMARY, exch_count() > 0 && mine);
        g_act(a, &n, A_EXCH_CANCEL, "Cancel", GA_PLAIN, 1);
        return n;
    }
    g_act(a, &n, A_PLAY, "Play", GA_PRIMARY, mine && G.npending > 0 && (!G.has_preview || G.preview_good));
    g_act(a, &n, A_RECALL, "Recall", GA_PLAIN, G.npending > 0);
    g_act(a, &n, A_SHUFFLE, "Shuffle", GA_PLAIN, G.norder > 1);
    g_act(a, &n, A_EXCH, "Exchange", GA_PLAIN, mine && G.bag >= G.norder + G.npending && G.bag > 0);
    g_act(a, &n, A_PASS, "Pass", GA_PLAIN, mine);
    return n;
}
static void gw_act(int id) {
    switch (id) {
    case A_PLAY: play(); break;
    case A_RECALL: recall(); break;
    case A_SHUFFLE: shuffle(); break;
    case A_EXCH: recall(); G.exchanging = 1; memset(G.exch, 0, sizeof G.exch); break;
    case A_EXCH_GO: exchange(); break;
    case A_EXCH_CANCEL: G.exchanging = 0; break;
    case A_PASS: tb_mov("PASS", 0); break;
    }
    tb_redraw();
}

static void gw_hint(char *out, int size) {
    if (G.exchanging) s_cpy(out, "Pick the tiles to exchange", size);
    else if (G.npending && G.has_preview && G.preview_good) s_fmt(out, size, "Play for %d, or lay more tiles", G.preview_pts);
    else s_cpy(out, "Your turn. Lay tiles on the board.", size);
}
static void gw_status(char *out, int size) {
    int i;
    char t[40];
    out[0] = 0;
    if (G.have_rack) {
        s_cpy(out, "Your rack: ", size);
        for (i = 0; i < G.norder; i++) { s_cat(out, i ? " " : "", size); if (G.order[i].c == '_') s_cat(out, "blank", size); else { t[0] = G.order[i].c; t[1] = 0; s_cat(out, t, size); } }
        s_cat(out, ". ", size);
    }
    s_fmt(t, sizeof t, "Bag %d.", G.bag);
    s_cat(out, t, size);
    if (G.have_last) { s_fmt(t, sizeof t, " Last play %s for %d.", G.last.word, G.last.pts); s_cat(out, t, size); }
}

/* ---- drawing -------------------------------------------------------------------------------------------- */
static unsigned prm_color(const gw_pal *p, const char *k) {
    return s_eq(k, "TW") ? p->tw : s_eq(k, "DW") ? p->dw : s_eq(k, "TL") ? p->tl : s_eq(k, "DL") ? p->dl : p->board;
}
static unsigned prm_ink(const gw_pal *p, const char *k) {
    return s_eq(k, "TW") ? p->label_tw : s_eq(k, "DW") ? p->label_dw : s_eq(k, "TL") ? p->label_tl : p->label_dl;
}
static const char *prm_label(const char *k) { return s_eq(k, "TW") ? "3W" : s_eq(k, "DW") ? "2W" : s_eq(k, "TL") ? "3L" : s_eq(k, "DL") ? "2L" : k; }
static void paint(pn_image *im, void *ctx) {
    const gw_pal *c = pal_gw();
    float w = (float)im->w, k = w / WB(), s = CELL * k, b = BB * k;
    int x, y, i;
    pn_paint bg = pn_solid(gx_shade(c->board, -0.25f), 1), grid = pn_solid(c->grid, 1);
    (void)ctx;
    pn_fill_rect(im, 0, 0, w, (float)im->h, &bg);
    pn_fill_rect(im, b - 2, b - 2, G.bw * s + 4, G.bh * s + 4, &grid);
    for (y = 1; y <= G.bh; y++) for (x = 1; x <= G.bw; x++) {
        const char *kind = G.prm[y - 1][x - 1];
        float X = b + (x - 1) * s, Y = b + (y - 1) * s, in = s * 0.035f > 1 ? s * 0.035f : 1;
        pn_paint col = pn_solid(kind[0] ? prm_color(c, kind) : c->board, 1);
        pn_fill_rect(im, X + in, Y + in, s - 2 * in, s - 2 * in, &col);
        if (kind[0]) {
            unsigned ink = prm_ink(c, kind);
            int center = G.have_ctr && x == G.ctr[0] && y == G.ctr[1];
            if (kind[1] == 'W') {
                pn_paint fr = pn_solid(ink, 0.7f);
                pn_path p;
                float lw = s * 0.04f > 1 ? s * 0.04f : 1;
                pn_path_begin(&p);
                pn_path_rect(&p, X + s * 0.12f, Y + s * 0.12f, s * 0.76f, s * 0.76f);
                pn_path_point(&p, X + s * 0.12f + lw, Y + s * 0.12f + lw); pn_path_point(&p, X + s * 0.12f + lw, Y + s * 0.88f - lw);
                pn_path_point(&p, X + s * 0.88f - lw, Y + s * 0.88f - lw); pn_path_point(&p, X + s * 0.88f - lw, Y + s * 0.12f + lw);
                pn_path_close(&p);
                pn_fill(im, &p, &fr);
            }
            if (center) {
                pn_paint st = pn_solid(ink, 1);
                pn_path p;
                pn_path_begin(&p);
                for (i = 0; i < 10; i++) {
                    float a = -3.14159f / 2 + i * 3.14159f / 5, r = i % 2 ? s * 0.13f : s * 0.3f;
                    pn_path_point(&p, X + s / 2 + r * (float)cos(a), Y + s / 2 + r * (float)sin(a));
                }
                pn_path_close(&p);
                pn_fill(im, &p, &st);
            } else tx_paint(im, prm_label(kind), X + s / 2, Y + s * 0.53f, s * 0.34f * 1.3f, 700, ink, 1);
        } else if (G.have_ctr && x == G.ctr[0] && y == G.ctr[1]) {
            pn_paint st = pn_solid(c->grid, 1);
            pn_path p;
            pn_path_begin(&p);
            for (i = 0; i < 10; i++) {
                float a = -3.14159f / 2 + i * 3.14159f / 5, r = i % 2 ? s * 0.13f : s * 0.3f;
                pn_path_point(&p, X + s / 2 + r * (float)cos(a), Y + s / 2 + r * (float)sin(a));
            }
            pn_path_close(&p);
            pn_fill(im, &p, &st);
        }
    }
    {
        unsigned lc = gx_shade(c->board, pal_lum(c->board) < 0.3f ? 0.65f : -0.6f);
        for (i = 1; i <= G.bw; i++) { char t[4]; t[0] = (char)('a' + i - 1); t[1] = 0; tx_paint(im, t, b + (i - 0.5f) * s, b / 2, b * 0.5f * 1.3f, 600, lc, 1); }
        for (i = 1; i <= G.bh; i++) { char t[4]; s_fmt(t, sizeof t, "%d", i); tx_paint(im, t, b / 2, b + (i - 0.5f) * s, b * 0.5f * 1.3f, 600, lc, 1); }
    }
}

static void tile(g_scene *sc, float x, float y, float z, char c, int blank, float lift, float rot, float k0) {
    static char texts[600][2], subs[600][4];
    static int k;
    const gw_pal *p = pal_gw();
    gx_item *it = g_item(sc, GX_TILE);
    k = (k + 1) % 600;
    it->x = x; it->y = y; it->z = z; it->w = TS * k0; it->h = TS * k0; it->d = 0.16f; it->a = p->tile; it->lift = lift; it->rot = rot;
    it->ink = blank ? p->blank : p->letter; it->ink2 = p->points;
    texts[k][0] = c == '_' ? 0 : s_upper(c); texts[k][1] = 0;
    it->text = texts[k];
    if (!blank && c != '_' && G.have_til) { s_fmt(subs[k], 4, "%d", points(c)); it->sub = subs[k]; }
}
static void quad(g_scene *sc, float x, float y, float z, float w, float h, int shape, unsigned c, float a) {
    gx_item *it = g_item(sc, GX_QUAD);
    it->x = x; it->y = y; it->z = z; it->w = w; it->h = h; it->shape = shape; it->a = c; it->alpha = a;
}

static void gw_frame(double now, g_scene *sc) {
    static char key[48];
    const gw_pal *p = pal_gw();
    gx_item *it;
    int x, y, i, anim = 0;
    if (!G.bw) {
        sc->view.w = 8; sc->view.h = 4; sc->view.pad = 0.2f; sc->bg = 0x121519;
        it = g_item(sc, GX_TEXT); it->x = 4; it->y = 2; it->text = "Waiting for the board"; it->size = 0.5f; it->a = 0xa3adb8; it->align = GX_CENTER;
        return;
    }
    {
        unsigned h = 2166136261u;
        for (y = 0; y < G.bh; y++) for (x = 0; x < G.bw; x++) { h ^= (unsigned)(G.prm[y][x][0] * 31 + G.prm[y][x][1]); h *= 16777619u; }
        h ^= p->board ^ (p->tw << 1) ^ (p->dw << 2) ^ (p->tl << 3) ^ (p->dl << 4) ^ (p->grid << 5) ^ (p->label_tw << 6) ^ (p->label_tl << 7);
        s_fmt(key, sizeof key, "gw%dx%d:%d:%d", G.bw, G.bh, (int)(h & 0x7fffffff), G.have_ctr ? G.ctr[0] * 100 + G.ctr[1] : 0);
    }
    sc->view.w = WB(); sc->view.h = tb_seat() >= 0 && G.have_rack ? HALL() : HB(); sc->view.tilt = 7; sc->view.pad = 0.15f; sc->view.z = 0.3f; sc->top_room = 1;
    sc->bg = 0x121519;
    it = g_item(sc, GX_BOARD); it->w = WB(); it->h = HB(); it->d = 0.4f; it->b = gx_shade(p->board, -0.4f); it->key = key; it->paint = paint;
    for (y = 1; y <= G.bh; y++) for (x = 1; x <= G.bw; x++) {
        char c = G.tiles[y - 1][x - 1];
        float z = 0, px, py;
        if (!c) continue;
        px = cell_x(x); py = cell_y(y);
        if (G.drop_at[y - 1][x - 1]) {
            double t = (now - G.drop_at[y - 1][x - 1]) / FLY_MS;
            if (t >= 1) G.drop_at[y - 1][x - 1] = 0;
            else {
                float e = ease((float)t);
                anim = 1;
                if (t < 0) continue;
                px = G.from[y - 1][x - 1][0] + (px - G.from[y - 1][x - 1][0]) * e;
                py = G.from[y - 1][x - 1][1] + (py - G.from[y - 1][x - 1][1]) * e;
                z = (float)sin(3.14159f * e) * 1.4f;
            }
        }
        it = g_item(sc, GX_SHADOW); it->x = px; it->y = py; it->r = 0.5f; it->alpha = 0.5f;
        tile(sc, px, py, z, c, c >= 'a' && c <= 'z', 0, 0, 1);
    }
    if (G.have_last) for (i = 0; i < G.last.len; i++) {
        int lx = G.last.x + (G.last.d == 'H' ? i : 0), ly = G.last.y + (G.last.d == 'V' ? i : 0);
        if (on_board(lx, ly)) quad(sc, cell_x(lx), cell_y(ly), 0, 1, 1, GX_FRAME, 0xe3a83c, 0.55f);
    }
    for (i = 0; i < G.npending; i++) {
        int in_hand = i == held_index();
        if (G.dragging && G.drag_laid == i) continue;
        if (in_hand && G.hov) continue;                     /* the tile follows the pointer, drawn below */
        quad(sc, cell_x(G.pending[i].x), cell_y(G.pending[i].y), 0, 1.02f, 1.02f, GX_ROUND, in_hand ? 0xffffff : G.has_preview && !G.preview_good ? 0xea6d62 : 0xffd27a, in_hand ? 0.9f : 0.75f);
        tile(sc, cell_x(G.pending[i].x), cell_y(G.pending[i].y), 0.04f, G.pending[i].c, G.pending[i].blank, in_hand ? 0.25f : 0, 0, 1);
    }
    /* the cursor, and the way typing goes */
    if (tb_board_focused() || (tb_seat() >= 0 && !G.npending && tb_my_turn())) {
        float cxp = cell_x(G.cursor[0]), cyp = cell_y(G.cursor[1]);
        quad(sc, cxp, cyp, 0, 1, 1, GX_FRAME, 0xffd27a, tb_board_focused() ? 0.95f : 0.45f);
        it = g_item(sc, GX_TEXT); it->x = cxp + (G.across ? 0.36f : 0); it->y = cyp + (G.across ? 0 : 0.36f); it->z = 0.2f;
        it->text = G.across ? TX_PLAY : TX_DOWN; it->size = 0.3f; it->a = 0xffd27a; it->align = GX_CENTER;
    }
    /* the rack */
    if (tb_seat() >= 0 && G.have_rack) {
        float rk = rack_k(), rw = (G.norder + G.npending > 7 ? G.norder + G.npending : 7) * SLOT * rk + 0.5f;
        it = g_item(sc, GX_BOX); it->x = WB() / 2; it->y = rack_y(); it->w = rw; it->h = rack_h(); it->d = 0.12f; it->r = 0.12f; it->a = 0x2b3037; it->spec = 0.05f;
        for (i = 0; i < G.norder; i++) {
            float tx = slot_x(i, G.norder), ty = rack_y(), lift = 0;
            if (G.dragging && G.drag_tile == G.order[i].id && fabs(G.dx - G.sx) + fabs(G.dy - G.sy) > 0.25f) continue;
            if (G.picked == G.order[i].id && G.hov && !G.dragging) continue;      /* the tile follows the pointer, drawn below */
            if (G.picked == G.order[i].id) lift = 0.25f;
            if (G.exchanging && G.exch[i]) { ty -= 0.35f; lift = 0.15f; }
            it = g_item(sc, GX_SHADOW); it->x = tx; it->y = ty; it->z = 0.12f; it->r = 0.48f * rk; it->alpha = 0.5f;
            tile(sc, tx, ty, 0.12f, G.order[i].c, 0, lift, 0, rk);
            if (G.picked == G.order[i].id) quad(sc, tx, ty, 0.13f, 1.08f * rk, 1.08f * rk, GX_ROUND, 0xffd27a, 0.5f);
        }
    }
    /* a tile being dragged, and where it would land */
    if (G.dragging && fabs(G.dx - G.sx) + fabs(G.dy - G.sy) > 0.25f) {
        char c = '_';
        int blank = 0, idx;
        if (G.drag_tile && (idx = rack_index(G.drag_tile)) >= 0) c = G.order[idx].c;
        else if (G.drag_laid >= 0 && G.drag_laid < G.npending) { c = G.pending[G.drag_laid].c; blank = G.pending[G.drag_laid].blank; }
        if (square_at(G.dx, G.dy, &x, &y) && is_free(x, y)) quad(sc, cell_x(x), cell_y(y), 0, 1, 1, GX_ROUND, 0xffd27a, 0.45f);
        it = g_item(sc, GX_SHADOW); it->x = G.dx + 0.25f; it->y = G.dy + 0.3f; it->r = 0.55f; it->alpha = 0.45f;
        tile(sc, G.dx, G.dy, 0.6f, c, blank, 0, -0.08f, 1);
    }
    /* a tile in hand follows the mouse, and the square under it, if it is free, is lit */
    if (G.hov && !G.dragging && holding()) {
        char c = '_';
        int blank = 0, idx, hi = held_index();
        if (hi >= 0) { c = G.pending[hi].c; blank = G.pending[hi].blank; }
        else if ((idx = rack_index(G.picked)) >= 0) c = G.order[idx].c;
        if (square_at(G.hx, G.hy, &x, &y) && is_free(x, y)) quad(sc, cell_x(x), cell_y(y), 0, 1, 1, GX_ROUND, 0xffd27a, 0.45f);
        it = g_item(sc, GX_SHADOW); it->x = G.hx + 0.25f; it->y = G.hy + 0.3f; it->r = 0.55f; it->alpha = 0.45f;
        tile(sc, G.hx, G.hy, 0.6f, c, blank, 0, -0.08f, 1);
    }
    /* the score of the tiles laid, by the last one */
    if (G.has_preview && G.preview_good && G.npending) {
        static char pts[8];
        laid *lp = &G.pending[G.npending - 1];
        quad(sc, cell_x(lp->x) + 0.5f, cell_y(lp->y) - 0.5f, 0.3f, 0.78f, 0.5f, GX_ROUND, 0x1d6b4e, 0.95f);
        s_fmt(pts, sizeof pts, "%d", G.preview_pts);
        it = g_item(sc, GX_TEXT); it->x = cell_x(lp->x) + 0.5f; it->y = cell_y(lp->y) - 0.5f; it->z = 0.31f; it->text = pts; it->size = 0.36f;
        it->a = 0xffffff; it->align = GX_CENTER;
    }
    G.anim_now = anim;
}
/* where things are on the surface, in points, for the tests: "rack i" for each tile of the rack, "square x y" for each square of
 * the board and "laid i" for each tile laid this turn */
int gw_spots(char *out, int size) {
    int i, x, y, o = 0;
    float px, py;
    out[0] = 0;
    if (!G.bw) return 0;
    for (i = 0; i < G.norder && o < size - 40; i++) {
        gx_project(slot_x(i, G.norder), rack_y(), 0, &px, &py);
        o += s_fmt(out + o, size - o, "rack %d %d %d\n", i, (int)(px + 0.5f), (int)(py + 0.5f));
    }
    for (i = 0; i < G.npending && o < size - 40; i++) {
        gx_project(cell_x(G.pending[i].x), cell_y(G.pending[i].y), 0, &px, &py);
        o += s_fmt(out + o, size - o, "laid %d %d %d\n", i, (int)(px + 0.5f), (int)(py + 0.5f));
    }
    for (y = 1; y <= G.bh; y++) for (x = 1; x <= G.bw && o < size - 40; x++) {
        gx_project(cell_x(x), cell_y(y), 0, &px, &py);
        o += s_fmt(out + o, size - o, "square %d %d %d %d\n", x, y, (int)(px + 0.5f), (int)(py + 0.5f));
    }
    return o;
}
static int gw_animating(double now) { (void)now; return G.anim_now; }
static void gw_palette(void) { tb_redraw(); }

const game_def g_gridwords = {"gridwords/1", "Grid Words", gw_open, gw_close, gw_view, gw_event, gw_describe, gw_frame, gw_animating,
                              gw_pointer, gw_key, gw_status, gw_hint, gw_actions, gw_act, 0, 0, gw_palette, 0, gw_event_ms, 0, 0};
