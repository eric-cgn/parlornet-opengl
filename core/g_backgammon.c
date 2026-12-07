/* ParlorNet Play's core: Backgammon (backgammon/1, docs/types/backgammon-1.md in the server's repository). A wooden
 * board with a beveled frame, felt and points; checkers that slide along an arc; dice that tumble on the side of the
 * player to move, a die grayed once a step used its number; and the doubling cube on the bar, or on its owner's
 * side once doubled. Your home board is at the bottom right, or at the bottom left when you chose that side (PREFS
 * bghome left): then the drawing and the pointer are mirrored, and everything else stays the same.
 *
 * A point holds five checkers a full checker apart. From six on they close up so the column stays within its half
 * of the board, and once they would be closer than half a checker, the column stops growing: its last checker,
 * the one nearest the middle, carries how many checkers it stands for, itself and the ones hidden under it. The
 * bar does the same. The trays hold the borne-off checkers edge on, and all fifteen fit.
 *
 * A click on a checker that can move picks it up, and the next click on a marked place drops it. The checker in hand is
 * drawn lifted and follows a mouse. Pressing on a checker, dragging it and letting go works as well. With two dice, a
 * place that both of them reach together is marked too, when every step on the way is open.
 *
 * Every action is around the board: Roll and Double, Take and Drop, Undo and Done. Enter and the space bar roll at
 * the start of a turn, move the checker the arrow keys picked during this turn, and finish the turn only once no
 * step is left to play. */
#include <math.h>
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "str.h"
#include "game.h"

#define W 16.0f
#define H 11.6f
#define FIELD_L 0.5f
#define BAR_L 6.5f
#define BAR_R 7.6f
#define TRAY_L 13.85f
#define TRAY_R 15.45f
#define TOP 0.5f
#define BOT 11.1f
#define PLEN 4.6f
#define R 0.46f
#define CH 0.2f
#define BAR_LEN 4.2f            /* the room for each side's checkers on the bar */
#define MIN_STEP R              /* checkers in a column are never closer than half a checker */

static const unsigned SEAT[2] = {0xf4efe5, 0xb3261e}, RIM[2] = {0xcfc6b4, 0x7e1a14}, INK[2] = {0x2a2420, 0xf4efe5};
#define WOOD 0x5b3b23
#define WOOD2 0x6d4a2d
#define MARK_DOT 0x14110d
#define MARK_RING 0xf4efe5

typedef struct { int pts[24], bar[2], off[2]; } model_t;
static struct {
    model_t m, shown;           /* the server's, and what is drawn (changed by events at once) */
    int dice[4], ndice, rolled[2], has_rolled, cube, owner, turn, started, match, score[2], game, crawford;
    char phase[12];
    char moves[40][12];
    int nmoves, cube_ok[2];
    int offer_seat, offer_points;
    char offer_kind[16];
    /* the dice as shown */
    double dice_start, dice_dur;
    int dice_seat, dice_vals[2], have_dice;
    float spin[2], axis[2][3];
    /* the pointer and the keys */
    char sel[8], hover[8], kbd[8];
    int aimed;                  /* the arrow keys picked something during this turn */
    int done;                   /* every step played: Done finishes the turn */
    int dragging, drag_moved;
    int held;                   /* a click picked the checker of sel up, and the next click drops it */
    int hov;                    /* 1: a mouse is over the board while a checker is held, and the checker follows it */
    char over[8];               /* the place the held checker would be dropped on, where the pointer is, or "" */
    float dx, dy, sx, sy;
    char drag_from[8];
    char chain[3][12];          /* the steps of a move over both dice that wait for the step before them to be played */
    int nchain;
    int offer_menu;
    int ev_used[4], nev_used;   /* the pips of the steps played back since the roll, to gray the dice as they are used */
    /* checkers flying in: the stack's key and where the top one comes from */
    struct { char key[8]; float x, y; double start, dur; } fly[8];
    int nfly;
} B;

static unsigned rnd = 12345;
static float tumble(void) { rnd = rnd * 1103515245u + 12345u; return ((rnd >> 8) & 0xffff) / 65536.0f; }
static float ease(float t) { return t < 0 ? 0 : t > 1 ? 1 : 1 - (1 - t) * (1 - t) * (1 - t); }
static int viewer(void) { return tb_seat() == 1 ? 1 : 0; }
static int mirror(void) { return tb_bg_left(); }

/* ---- where things are, in board units ------------------------------------------------------------------------- */
static int disp(int p) { return viewer() == 1 ? 25 - p : p; }
static int column(int p) { int d = disp(p); return d <= 12 ? 12 - d : d - 13; }
static float col_x(int c) { return c < 6 ? FIELD_L + c + 0.5f : BAR_R + (c - 6) + 0.5f; }
static int is_top(int p) { return disp(p) >= 13; }

/* how many checkers a column of n shows, and how far apart, in room long */
static int shown_of(int n, float room) {
    int most = 1 + (int)((room - 2 * R) / MIN_STEP + 0.001f);
    return n < most ? n : most;
}
static float step_of(int n, float room, float full) {
    int k = shown_of(n, room);
    if (k <= 1) return full;
    return (room - 2 * R) / (k - 1) < full ? (room - 2 * R) / (k - 1) : full;
}
/* A column that holds more checkers than it draws shows a number on the last one drawn: how many checkers that
 * one stands for, itself and the ones hidden under it. A column that fits shows none, so the number is at least 2,
 * and it is never the column's whole count. Place is the room the column has: a point or the bar. */
int bg_stack_number(int n, int on_bar) {
    int k = shown_of(n, on_bar ? BAR_LEN : PLEN);
    return n > k ? n - k + 1 : 0;
}
static int overflow_number(int n, int drawn) { return n > drawn ? n - drawn + 1 : 0; }
typedef struct { float x, y, z; int slab; } pos_t;
/* the i-th place (0 at the edge) of a stack of n; key: "p13", "bar0", "off1" */
static pos_t stack_pos(const char *key, int i, int n) {
    pos_t p;
    memset(&p, 0, sizeof p);
    if (key[0] == 'p') {
        int pt = (int)s_num(key + 1);
        float st = step_of(n, PLEN, 2 * R);
        if (i >= shown_of(n, PLEN)) i = shown_of(n, PLEN) - 1;
        p.x = col_x(column(pt));
        p.y = is_top(pt) ? TOP + R + i * st : BOT - R - i * st;
        return p;
    }
    if (key[0] == 'b') {
        int mine = (int)s_num(key + 3) == viewer();
        float st = step_of(n, BAR_LEN, 2 * R * 0.95f);
        if (i >= shown_of(n, BAR_LEN)) i = shown_of(n, BAR_LEN) - 1;
        p.x = (BAR_L + BAR_R) / 2; p.z = 0.12f;
        p.y = mine ? 4.7f - R - i * st : 6.9f + R + i * st;
        return p;
    }
    {
        int own = (int)s_num(key + 3) == viewer();
        p.x = (TRAY_L + TRAY_R) / 2; p.slab = 1;
        p.y = own ? BOT - 0.2f - i * 0.29f : TOP + 0.2f + i * 0.29f;
    }
    return p;
}
static int count(const model_t *m, const char *key) {
    if (key[0] == 'p') { int v = m->pts[s_num(key + 1) - 1]; return v < 0 ? -v : v; }
    return key[0] == 'b' ? m->bar[s_num(key + 3)] : m->off[s_num(key + 3)];
}
static int room_shown(const char *key, int n) {
    return key[0] == 'p' ? shown_of(n, PLEN) : key[0] == 'b' ? shown_of(n, BAR_LEN) : n;
}
static pos_t top_pos(const model_t *m, const char *key) {
    int n = count(m, key);
    return stack_pos(key, (room_shown(key, n) > 0 ? room_shown(key, n) : 1) - 1, n > 0 ? n : 1);
}
/* Where the mark of a point the picked checker may go to is drawn. It is the place the checker would take, flat on the
 * board. The marks are painted before the checkers, so a checker covers whatever lies under it. A column of five or more
 * closes up as it grows, so the place after its last checker is the place of that checker, and a mark there would be
 * hidden. The mark then goes around the column's top checker, as a ring that is wider than the checker, and around is 1. */
#define MARK_AROUND 1.5f        /* the width of that ring, in checkers */
static pos_t dest_mark(const model_t *m, const char *key, int *around) {
    int c = count(m, key);
    pos_t top = top_pos(m, key), p = stack_pos(key, room_shown(key, c + 1) - 1, c + 1);
    float gap = p.y > top.y ? p.y - top.y : top.y - p.y;
    *around = c > 0 && gap < 2 * R - 0.01f;
    return *around ? top : p;
}
/* the mark's outer radius in board units: the ring's band ends at 7/8 of its width */
static float mark_radius(int around, float big) { return (around ? 2 * R * MARK_AROUND : 1.35f * R) * big * 0.5f * 0.875f; }
static void key_of(int seat, const char *where, char *out) {
    if (s_eq(where, "bar")) s_fmt(out, 8, "bar%d", seat);
    else if (s_eq(where, "off")) s_fmt(out, 8, "off%d", seat);
    else s_fmt(out, 8, "p%s", where);
}
static void take(model_t *m, const char *key, int seat) {
    if (key[0] == 'p') m->pts[s_num(key + 1) - 1] -= seat == 0 ? 1 : -1;
    else if (key[0] == 'b') m->bar[seat]--; else m->off[seat]--;
}
static void put(model_t *m, const char *key, int seat) {
    if (key[0] == 'p') m->pts[s_num(key + 1) - 1] += seat == 0 ? 1 : -1;
    else if (key[0] == 'b') m->bar[seat]++; else m->off[seat]++;
}
/* a checker moves: from the top of one stack to the top of another, along an arc */
static void fly(int seat, const char *from, const char *to, double delay) {
    pos_t a = top_pos(&B.shown, from);
    int i;
    take(&B.shown, from, seat);
    put(&B.shown, to, seat);
    if (!tb_motion()) return;
    for (i = 0; i < B.nfly && !s_eq(B.fly[i].key, to); i++) {}
    if (i == B.nfly) { if (B.nfly == 8) return; B.nfly++; }
    s_cpy(B.fly[i].key, to, 8);
    B.fly[i].x = a.x; B.fly[i].y = a.y; B.fly[i].start = pf_now_ms() + delay; B.fly[i].dur = 420;
}

/* ---- the view and the events --------------------------------------------------------------------------------- */
static struct { int kind, held, shown; double due; } AU;       /* the automatic roll and end of turn, below */
static void bg_open(void) { memset(&AU, 0, sizeof AU); memset(&B, 0, sizeof B); B.cube = 1; B.owner = -1; B.turn = -1; }
static void bg_close(void) {}

static int moves_from(const char *from, int *idx);
static void auto_update(void);
static void bg_view(int n, const char **lines) {
    int i, k, new_turn, started = 0, tmp[24];
    char phase[12];
    int turn = -1;
    phase[0] = 0;
    B.ndice = 0; B.has_rolled = 0; B.cube = 1; B.owner = -1; B.nmoves = 0; B.cube_ok[0] = B.cube_ok[1] = 0;
    B.match = 0; B.score[0] = B.score[1] = 0; B.game = 1; B.crawford = 0; B.offer_seat = -1;
    for (i = 0; i < n; i++) {
        s_words w;
        const char *t;
        s_split(&w, lines[i]);
        t = s_word(&w, 0);
        if (s_eq(t, "P")) { int at = (int)s_num(w.w[1]); for (k = 2; k < w.n; k++) if (at - 1 + k - 2 < 24 && at - 1 + k - 2 >= 0) B.m.pts[at - 1 + k - 2] = (int)s_num(w.w[k]); started = 1; }
        else if (s_eq(t, "B")) { B.m.bar[0] = (int)s_num(s_word(&w, 1)); B.m.bar[1] = (int)s_num(s_word(&w, 2)); }
        else if (s_eq(t, "O")) { B.m.off[0] = (int)s_num(s_word(&w, 1)); B.m.off[1] = (int)s_num(s_word(&w, 2)); }
        else if (s_eq(t, "D")) { for (k = 1; k < w.n && B.ndice < 4; k++) B.dice[B.ndice++] = (int)s_num(w.w[k]); }
        else if (s_eq(t, "DR")) { B.rolled[0] = (int)s_num(s_word(&w, 1)); B.rolled[1] = (int)s_num(s_word(&w, 2)); B.has_rolled = 1; }
        else if (s_eq(t, "C")) { B.cube = (int)s_num(s_word(&w, 1)); B.owner = s_eq(s_word(&w, 2), "-") ? -1 : (int)s_num(s_word(&w, 2)); }
        else if (s_eq(t, "W")) turn = s_eq(s_word(&w, 1), "-") ? -1 : (int)s_num(s_word(&w, 1));
        else if (s_eq(t, "Q")) s_cpy(phase, s_word(&w, 1), sizeof phase);
        else if (s_eq(t, "M") && B.nmoves < 40) s_cpy(B.moves[B.nmoves++], s_word(&w, 1), 12);
        else if (s_eq(t, "CA")) { B.cube_ok[0] = s_eq(s_word(&w, 1), "1"); B.cube_ok[1] = s_eq(s_word(&w, 2), "1"); }
        else if (s_eq(t, "L")) B.match = (int)s_num(s_word(&w, 1));
        else if (s_eq(t, "T") && w.n == 3) { int s = (int)s_num(w.w[1]); if (s == 0 || s == 1) B.score[s] = (int)s_num(w.w[2]); }
        else if (s_eq(t, "G")) { B.game = (int)s_num(s_word(&w, 1)); B.crawford = w.n > 2 && strstr(lines[i], "crawford") != 0; }
        else if (s_eq(t, "RS")) { B.offer_seat = (int)s_num(s_word(&w, 1)); B.offer_points = (int)s_num(s_word(&w, 2)); s_cpy(B.offer_kind, s_word(&w, 3), sizeof B.offer_kind); }
    }
    if (started) B.started = 1;
    new_turn = turn != B.turn || !s_eq(phase, B.phase);
    B.turn = turn;
    s_cpy(B.phase, phase, sizeof B.phase);
    B.shown = B.m;
    {
        /* a checker still in flight keeps flying to a place the view agrees it is in */
        int f, g = 0;
        for (f = 0; f < B.nfly; f++) if (count(&B.shown, B.fly[f].key) > 0) B.fly[g++] = B.fly[f];
        B.nfly = g;
    }
    B.nev_used = 0;
    if (new_turn) { B.sel[0] = 0; B.kbd[0] = 0; B.aimed = 0; B.offer_menu = 0; B.held = 0; B.hov = 0; B.dragging = 0; B.nchain = 0; }
    /* a checker in hand whose place has nothing to move any more goes back */
    if (B.sel[0] && !moves_from(B.sel, tmp)) { B.sel[0] = 0; B.held = 0; B.hov = 0; B.dragging = 0; }
    if (!(s_eq(B.phase, "move") && tb_my_turn())) B.done = 0;
    /* nothing can be played: the turn is complete, with a die left or not */
    if (s_eq(B.phase, "move") && tb_my_turn() && !B.nmoves) B.done = 1;
    if (!B.have_dice && B.has_rolled) { B.have_dice = 1; B.dice_seat = B.turn; B.dice_vals[0] = B.rolled[0]; B.dice_vals[1] = B.rolled[1]; B.dice_dur = 0; }
    auto_update();
}

/* the pips a step uses: how far it goes, counting the bar as before the first point and off as past the last */
static int pos_of(int seat, const char *x) {
    if (s_eq(x, "bar")) return seat == 0 ? 25 : 0;
    if (s_eq(x, "off")) return seat == 0 ? 0 : 25;
    return (int)s_num(x);
}
static int step_pips(int seat, const char *from, const char *to) {
    int d = pos_of(seat, to) - pos_of(seat, from);
    return seat == 0 ? -d : d;
}
/* how long the table waits after an event of a turn before it plays the next: a roll while the dice tumble, a
 * step while its checker flies, and nothing for what this player did, which is on the screen already. Past a few
 * events waiting, the steps come faster, and past many they are not shown moving. */
int bg_event_ms(const char *text, int backlog) {
    s_words w;
    const char *k;
    int s;
    if (!tb_motion()) return 0;
    s_split(&w, text);
    k = s_word(&w, 0);
    s = s_eq(k, "OPEN") ? -2 : (int)s_num(s_word(&w, 1));
    if (s == tb_seat()) return 0;
    if (s_eq(k, "ROLL") || s_eq(k, "OPEN")) return backlog >= 8 ? 0 : backlog >= 4 ? 400 : 1150;
    if (s_eq(k, "STEP") || s_eq(k, "UNDO")) {
        int hit = s_eq(s_word(&w, 4), "HIT") ? 250 : 0;
        return backlog >= 10 ? 0 : backlog >= 5 ? 130 + hit / 2 : 480 + hit;
    }
    return 0;
}

static void bg_event(const char *text, int quiet) {
    s_words w;
    const char *k;
    double now = pf_now_ms();
    s_split(&w, text);
    k = s_word(&w, 0);
    if (s_eq(k, "ROLL") || s_eq(k, "OPEN")) {
        int open = s_eq(k, "OPEN"), i;
        B.have_dice = 1;
        B.dice_seat = open ? -1 : (int)s_num(s_word(&w, 1));
        B.dice_vals[0] = (int)s_num(s_word(&w, open ? 1 : 2)); B.dice_vals[1] = (int)s_num(s_word(&w, open ? 2 : 3));
        B.dice_start = now; B.dice_dur = quiet || !tb_motion() ? 0 : 950;
        B.nev_used = 0;
        for (i = 0; i < 2; i++) { B.spin[i] = tumble() * 6; B.axis[i][0] = tumble() - 0.5f; B.axis[i][1] = tumble() - 0.5f; B.axis[i][2] = tumble(); }
        if (!quiet) tb_sound(PF_SND_DICE);
    } else if ((s_eq(k, "STEP") || s_eq(k, "UNDO")) && !quiet) {
        /* the table plays the steps of a turn one after another (bg_event_ms), so each flies as it comes */
        int s = (int)s_num(s_word(&w, 1));
        char a[8], b[8];
        if (s_eq(k, "UNDO")) {
            key_of(s, s_word(&w, 3), a); key_of(s, s_word(&w, 2), b); fly(s, a, b, 0);
            if (B.nev_used) B.nev_used--;
        } else {
            if (s_eq(s_word(&w, 4), "HIT")) { key_of(1 - s, s_word(&w, 3), a); s_fmt(b, 8, "bar%d", 1 - s); fly(1 - s, a, b, 250); }
            key_of(s, s_word(&w, 2), a); key_of(s, s_word(&w, 3), b); fly(s, a, b, 0);
            if (B.nev_used < 4) B.ev_used[B.nev_used++] = step_pips(s, s_word(&w, 2), s_word(&w, 3));
        }
        tb_sound(PF_SND_PLACE);
    } else if (s_eq(k, "NEXT")) B.nev_used = 0;
    tb_redraw();
}

static const char *where(const char *x) { return s_eq(x, "bar") ? "the bar" : s_eq(x, "off") ? "off" : x; }
static int bg_describe(const char *text, char *out, int size) {
    s_words w;
    const char *k;
    s_split(&w, text);
    k = s_word(&w, 0);
#define NM(i) tb_name((int)s_num(s_word(&w, i)))
    if (s_eq(k, "OPEN")) s_fmt(out, size, "Opening roll: %s %s, %s %s", tb_name(0), s_word(&w, 1), tb_name(1), s_word(&w, 2));
    else if (s_eq(k, "ROLL")) s_fmt(out, size, "%s rolls %s and %s", NM(1), s_word(&w, 2), s_word(&w, 3));
    else if (s_eq(k, "STEP")) s_fmt(out, size, "%s moves %s to %s%s", NM(1), where(s_word(&w, 2)), where(s_word(&w, 3)), s_eq(s_word(&w, 4), "HIT") ? ", a hit" : "");
    else if (s_eq(k, "UNDO")) s_fmt(out, size, "%s takes back %s to %s", NM(1), where(s_word(&w, 2)), where(s_word(&w, 3)));
    else if (s_eq(k, "PASS")) s_fmt(out, size, "%s cannot move", NM(1));
    else if (s_eq(k, "DBL")) s_fmt(out, size, "%s doubles to %s", NM(1), s_word(&w, 2));
    else if (s_eq(k, "TAKE")) s_fmt(out, size, "%s takes, and the cube is at %s", NM(1), s_word(&w, 2));
    else if (s_eq(k, "DROP")) s_fmt(out, size, "%s drops", NM(1));
    else if (s_eq(k, "OFFER")) s_fmt(out, size, "%s offers to resign (%s, %s point%s)", NM(1), s_word(&w, 3), s_word(&w, 2), s_eq(s_word(&w, 2), "1") ? "" : "s");
    else if (s_eq(k, "ACCEPT")) s_fmt(out, size, "%s accepts the resignation", NM(1));
    else if (s_eq(k, "REJECT")) s_fmt(out, size, "%s rejects the resignation", NM(1));
    else if (s_eq(k, "WON")) s_fmt(out, size, "%s wins the game, %s point%s (%s)", NM(1), s_word(&w, 2), s_eq(s_word(&w, 2), "1") ? "" : "s", s_word(&w, 3));
    else if (s_eq(k, "SCORE")) s_fmt(out, size, "Match score: %s to %s", s_word(&w, 1), s_word(&w, 2));
    else if (s_eq(k, "GAME")) s_fmt(out, size, w.n > 2 ? "Game %s (Crawford)" : "Game %s", s_word(&w, 1));
    else if (s_eq(k, "STEPS")) { out[0] = 0; return 1; }
    else if (s_eq(k, "END") && s_eq(s_word(&w, 1), "win")) {
        const char *how = s_word(&w, 4);
        s_fmt(out, size, "Game over: %s wins %s point%s%s%s%s", NM(2), s_word(&w, 3), s_eq(s_word(&w, 3), "1") ? "" : "s",
              how[0] && !s_eq(how, "single") ? " (" : "", how[0] && !s_eq(how, "single") ? how : "", how[0] && !s_eq(how, "single") ? ")" : "");
    } else return 0;
#undef NM
    return 1;
}

/* ---- moving ------------------------------------------------------------------------------------------------- */
static int can_move(void) { return tb_my_turn() && s_eq(B.phase, "move") && B.nmoves > 0; }
/* the steps from a place ("13", "bar") */
static int moves_from(const char *from, int *idx) {
    int i, n = 0, len = (int)strlen(from);
    for (i = 0; i < B.nmoves; i++) if (!strncmp(B.moves[i], from, (size_t)len) && B.moves[i][len] == '-') idx[n++] = i;
    return n;
}
static int find_move(const char *tok) { int i; for (i = 0; i < B.nmoves; i++) if (s_eq(B.moves[i], tok)) return i; return -1; }
/* the step that waits after a step of a move over both dice: it goes once the board after the first is in, and only
 * if the list of legal steps has it */
static void played(const char *final) {
    if (B.nchain && s_starts(final, "OK")) {
        char tok[12];
        s_cpy(tok, B.chain[0], sizeof tok);
        memmove(B.chain[0], B.chain[1], sizeof B.chain[0] * 2);
        B.nchain--;
        if (find_move(tok) >= 0) { tb_mov(tok, played); return; }
        B.nchain = 0;
        tb_toast("The second step of that move is not possible. You can undo the first.", 0);
        return;
    }
    B.nchain = 0;
    if (s_eq(final, "OK done")) { B.done = 1; tb_say("All steps are played. Press Done to finish the turn, or undo a step."); }
}
static void play(const char *tok) {
    B.sel[0] = 0; B.kbd[0] = 0; B.dragging = 0; B.held = 0; B.nchain = 0;
    tb_mov(tok, played);
}

/* Where the checker of a place can go: each legal step, and each move over both dice (or, with a double, over more of
 * its dice) whose steps are all open. The list of legal steps has the first step of such a move. The later steps are
 * not in it before the first is played, so they are checked against the board here, and again against the list when
 * their turn comes. */
typedef struct { char to[8]; char tok[4][12]; int n; } plan_t;
static int opp_count(int p) { int v = B.m.pts[p - 1]; if (tb_seat() == 1) v = -v; return v < 0 ? -v : 0; }
static int plans_from(const char *from, plan_t *pl, int max) {
    int idx[24], n, i, k, np = 0, seat = tb_seat() == 1 ? 1 : 0, dir = seat ? 1 : -1, base, same = 1;
    n = moves_from(from, idx);
    for (i = 0; i < n && np < max; i++) {
        const char *to = strchr(B.moves[idx[i]], '-') + 1;
        memset(&pl[np], 0, sizeof pl[np]);
        s_cpy(pl[np].to, to, sizeof pl[np].to);
        s_cpy(pl[np].tok[0], B.moves[idx[i]], sizeof pl[np].tok[0]);
        pl[np++].n = 1;
    }
    if (B.ndice < 2 || (s_eq(from, "bar") && B.m.bar[seat] != 1)) return np;
    base = pos_of(seat, from);
    for (k = 1; k < B.ndice; k++) if (B.dice[k] != B.dice[0]) same = 0;
    if (same) {
        /* a double: the places 2, 3 and 4 dice away, when every place on the way is open */
        int d = B.dice[0], pos = base, step;
        for (step = 1; step <= B.ndice && np < max; step++) {
            pos += dir * d;
            if (pos < 1 || pos > 24 || opp_count(pos) > 1) break;
            if (step == 1) continue;
            memset(&pl[np], 0, sizeof pl[np]);
            s_fmt(pl[np].to, sizeof pl[np].to, "%d", pos);
            s_cpy(pl[np].tok[0], pl[0].tok[0], sizeof pl[np].tok[0]);
            for (k = 1; k < step; k++) {
                s_fmt(pl[np].tok[k], sizeof pl[np].tok[k], "%d-%d", base + dir * d * k, base + dir * d * (k + 1));
            }
            pl[np++].n = step;
        }
        return np;
    }
    for (i = 0; i < n && np < max; i++) {
        int d1 = step_pips(seat, from, pl[i].to), e, dest, mid = pos_of(seat, pl[i].to), dup = 0;
        if (s_eq(pl[i].to, "off") || pl[i].n != 1 || d1 < 1) continue;
        e = B.dice[0] == d1 ? B.dice[1] : B.dice[0];
        if (B.dice[0] != d1 && B.dice[1] != d1) continue;
        dest = mid + dir * e;
        if (dest < 1 || dest > 24 || opp_count(dest) > 1) continue;
        for (k = 0; k < np; k++) { char t[8]; s_fmt(t, sizeof t, "%d", dest); if (s_eq(pl[k].to, t)) dup = 1; }
        if (dup) continue;
        memset(&pl[np], 0, sizeof pl[np]);
        s_fmt(pl[np].to, sizeof pl[np].to, "%d", dest);
        s_cpy(pl[np].tok[0], pl[i].tok[0], sizeof pl[np].tok[0]);
        s_fmt(pl[np].tok[1], sizeof pl[np].tok[1], "%d-%d", mid, dest);
        pl[np++].n = 2;
    }
    return np;
}
static int find_plan(const plan_t *pl, int n, const char *to) {
    int i;
    for (i = 0; i < n; i++) if (s_eq(pl[i].to, to)) return i;
    return -1;
}
/* drops the checker in hand on a place: the plan's first step goes now and the rest follow */
static void drop(const plan_t *p) {
    int i;
    B.sel[0] = 0; B.kbd[0] = 0; B.dragging = 0; B.held = 0; B.hov = 0; B.over[0] = 0;
    B.nchain = p->n - 1;
    for (i = 1; i < p->n; i++) s_cpy(B.chain[i - 1], p->tok[i], sizeof B.chain[0]);
    tb_mov(p->tok[0], played);
}
static void cmd(const char *tok) { tb_mov(tok, 0); }
static void finish(void) { B.done = 0; tb_end(); }
static void undo(void) { B.done = 0; tb_und(); }

/* the stack under a board point: "bar", a point's number, or "" */
static void source_at(float x, float y, char *out) {
    int c = -1, top, d;
    out[0] = 0;
    if (x > BAR_L && x < BAR_R && y > TOP && y < BOT) { s_cpy(out, "bar", 8); return; }
    if (x >= FIELD_L && x < BAR_L) c = (int)(x - FIELD_L);
    else if (x >= BAR_R && x < BAR_R + 6) c = 6 + (int)(x - BAR_R);
    if (c < 0 || y < TOP || y > BOT) return;
    top = y < H / 2;
    d = top ? 13 + c : 12 - c;
    s_fmt(out, 8, "%d", viewer() == 1 ? 25 - d : d);
}
static void target_at(float x, float y, char *out) {
    if (x >= TRAY_L - 0.1f && x <= TRAY_R + 0.2f) { s_cpy(out, "off", 8); return; }
    source_at(x, y, out);
    if (s_eq(out, "bar")) out[0] = 0;
}
static void board_point(float px, float py, float z, float *x, float *y) {
    tb_at(px, py, z, x, y);
    if (mirror()) *x = W - *x;
}

/* ---- the automatic roll and end of turn ------------------------------------------------------------------------
 * Like the telnet front end: at the start of the player's turn the dice are rolled after a countdown of five seconds,
 * and once nothing is left to play the turn is ended after another. A press of the pointer or a key anywhere stops the
 * countdown and leaves the roll, or Done and Undo, to the player. A countdown that was stopped or that ran does not
 * start again until the turn moves on. The countdowns run here and leave the server's turn clock alone. */
#define AUTO_MS 5000
enum { AU_NONE, AU_ROLL, AU_END };
static int auto_kind_now(void) {
    if (!tb_auto_turn() || tb_over() || !tb_my_turn() || B.offer_menu) return AU_NONE;
    if (s_eq(B.phase, "roll")) return AU_ROLL;
    if (s_eq(B.phase, "move") && !B.nmoves && !B.dragging) return AU_END;
    return AU_NONE;
}
static int auto_left(double now) {
    int n = (int)((AU.due - now + 999) / 1000);
    return n < 1 ? 1 : n > 5 ? 5 : n;
}
static void auto_text(char *out, int size) {
    int n = auto_left(pf_now_ms());
    char t[16];
    s_fmt(t, sizeof t, "%d second%s", n, n == 1 ? "" : "s");
    if (AU.kind == AU_END) s_fmt(out, size, "Ending your turn in %s. Tap or press a key to undo.", t);
    else s_fmt(out, size, "Rolling in %s. Tap or press a key to %s.", t, B.cube_ok[tb_seat() == 1 ? 1 : 0] ? "double or wait" : "wait");
}
/* the next change of the number: the whole second after the start */
static void auto_wake(double now) {
    double left = AU.due - now, part = left - (double)((int)(left / 1000)) * 1000;
    tb_wake(part < 1 ? 1000 : (int)(part + 1));
}
static void auto_update(void) {
    double now = pf_now_ms();
    int k = auto_kind_now();
    char t[96];
    if (!k) { AU.kind = AU.held = 0; return; }
    if (k == AU.held) { AU.kind = 0; return; }
    if (AU.kind != k) {
        AU.kind = k; AU.due = now + AUTO_MS; AU.shown = 5;
        auto_text(t, sizeof t);
        tb_say(t);
        tb_redraw();
        auto_wake(now);
        return;
    }
    if (now >= AU.due) {
        AU.held = k; AU.kind = 0;
        if (k == AU_ROLL) cmd("roll"); else finish();
        tb_redraw();
        return;
    }
    if (auto_left(now) != AU.shown) { AU.shown = auto_left(now); tb_redraw(); }
    auto_wake(now);
}
static void auto_stop(void) {
    if (!AU.kind) return;
    AU.held = AU.kind; AU.kind = 0;
    tb_say("Automatic play stopped.");
    tb_redraw();
}

/* What the pointer shows: a checker in hand is the closed hand, and a checker that can be picked up is the open hand. */
static void pointer_shape(const char *here) {
    int idx[24];
    tb_cursor(B.dragging || B.held ? PF_CUR_GRABBING : can_move() && here[0] && moves_from(here, idx) > 0 ? PF_CUR_GRAB : PF_CUR_DEFAULT);
}
/* the checker goes back where it was, with nothing played */
static void put_back(void) {
    if (!B.sel[0] && !B.held && !B.dragging) return;
    B.sel[0] = 0; B.kbd[0] = 0; B.dragging = 0; B.held = 0; B.hov = 0; B.over[0] = 0;
    tb_redraw();
}
/* the place under the pointer that the checker in hand may be dropped on, or "" */
static void note_over(float x, float y) {
    char t[8];
    plan_t pl[8];
    int np;
    B.over[0] = 0;
    if (!B.sel[0]) return;
    target_at(x, y, t);
    np = plans_from(B.sel, pl, 8);
    if (t[0] && find_plan(pl, np, t) >= 0) s_cpy(B.over, t, sizeof B.over);
}

/* One click picks a checker up, and the next click drops it on a marked place. Pressing on a checker, dragging it and
 * letting go on a marked place does the same. A click anywhere else, on the place it came from, or Escape puts it back.
 * A checker in hand is drawn lifted and follows a mouse, and the place under it that it may go to is lit. */
static void bg_pointer(int kind, float px, float py, int id, int touch, int mods) {
    float x, y;
    char here[8], t[8];
    plan_t pl[8];
    int idx[24], n, np;
    (void)id; (void)mods;
    board_point(px, py, 0, &x, &y);
    source_at(x, y, here);
    if (kind == PN_LEAVE) { B.hover[0] = 0; B.hov = 0; tb_cursor(PF_CUR_DEFAULT); tb_redraw(); return; }
    if (kind == PN_MOVE) {
        int h = can_move() && here[0] && moves_from(here, idx) > 0;
        if (B.dragging || (B.held && !touch)) { board_point(px, py, 0.7f, &B.dx, &B.dy); B.hov = 1; tb_redraw(); }
        note_over(x, y);
        if (!s_eq(h ? here : "", B.hover)) { s_cpy(B.hover, h ? here : "", 8); tb_redraw(); }
        pointer_shape(here);
        return;
    }
    if (!can_move()) return;
    if (kind == PN_DOWN) {
        if (B.held || B.sel[0]) {
            /* a checker is in hand: this click drops it on a marked place, or puts it back */
            target_at(x, y, t);
            np = plans_from(B.sel, pl, 8);
            n = t[0] ? find_plan(pl, np, t) : -1;
            if (n >= 0) { drop(&pl[n]); pointer_shape(here); return; }
            if (!here[0] || s_eq(here, B.sel) || !moves_from(here, idx)) { put_back(); pointer_shape(here); return; }
        }
        if (here[0] && moves_from(here, idx)) {
            /* pressing on a checker that can move: it is in hand if this turns out to be a click, or dragged if the pointer moves */
            s_cpy(B.sel, here, 8); s_cpy(B.drag_from, here, 8);
            B.held = 0; B.hov = 0; B.dragging = 1; B.drag_moved = 0;
            B.sx = x; B.sy = y;
            board_point(px, py, 0.7f, &B.dx, &B.dy);
        } else put_back();
        pointer_shape(here);
        tb_redraw();
    } else if (kind == PN_UP && B.dragging) {
        float hx, hy, moved;
        board_point(px, py, 0.7f, &hx, &hy);
        moved = (float)sqrt((x - B.sx) * (x - B.sx) + (y - B.sy) * (y - B.sy));
        B.dragging = 0;
        if (moved > 0.4f) {
            /* dragged: dropped where it was let go, or back where it came from */
            target_at(hx, hy, t);
            np = plans_from(B.drag_from, pl, 8);
            n = t[0] ? find_plan(pl, np, t) : -1;
            if (n >= 0) { drop(&pl[n]); pointer_shape(here); return; }
            put_back();
        } else {
            B.held = 1;
            B.hov = !touch;
            tb_say("Picked up. Click a marked place to drop it, or click it again to put it back.");
        }
        pointer_shape(here);
        tb_redraw();
    } else if (kind == PN_CANCEL) { B.dragging = 0; if (!B.held) B.sel[0] = 0; pointer_shape(here); tb_redraw(); }
}

static int bg_key(int key, int mods) {
    int idx[24], n, i, at;
    char srcs[24][8];
    int ns = 0;
    if (tb_my_turn() && s_eq(B.phase, "roll")) {
        /* the obvious next step at the start of a turn: rolling */
        if (key == 'r' || key == 'R' || key == PN_K_ENTER || key == ' ') { cmd("roll"); return 1; }
    }
    if (tb_my_turn() && s_eq(B.phase, "move")) {
        if (key == 'u' || key == 'U') { undo(); return 1; }
        /* Done takes a key only once nothing is left to play */
        if ((key == PN_K_ENTER || key == ' ') && B.done && !B.nmoves) { finish(); return 1; }
    }
    if (!can_move()) {
        if (key == PN_K_ENTER || key == ' ') { tb_say(tb_my_turn() ? "Nothing to do with Enter now." : "It isn't your turn."); return 1; }
        return 0;
    }
    for (i = 0; i < B.nmoves; i++) {
        char s[8];
        int k;
        const char *dash = strchr(B.moves[i], '-');
        int len = dash ? (int)(dash - B.moves[i]) : 0;
        if (len <= 0 || len > 7) continue;
        memcpy(s, B.moves[i], (size_t)len); s[len] = 0;
        for (k = 0; k < ns && !s_eq(srcs[k], s); k++) {}
        if (k == ns) s_cpy(srcs[ns++], s, 8);
    }
    if (key == PN_K_LEFT || key == PN_K_RIGHT || key == PN_K_UP || key == PN_K_DOWN) {
        int dir = key == PN_K_LEFT || key == PN_K_UP ? -1 : 1;
        char m[160];
        B.aimed = 1;
        if (!B.sel[0]) {
            for (at = 0; at < ns && !s_eq(srcs[at], B.kbd); at++) {}
            at = at == ns ? 0 : (at + dir + ns) % ns;
            s_cpy(B.kbd, srcs[at], 8);
            n = moves_from(B.kbd, idx);
            s_fmt(m, sizeof m, "From %s: %d step%s", where(B.kbd), n, n == 1 ? "" : "s");
            tb_say(m);
        } else {
            n = moves_from(B.sel, idx);
            for (at = 0; at < n && !s_eq(B.moves[idx[at]], B.kbd); at++) {}
            at = at == n ? 0 : (at + dir + n) % n;
            s_cpy(B.kbd, B.moves[idx[at]], 8);
            s_fmt(m, sizeof m, "To %s", where(strchr(B.kbd, '-') + 1));
            tb_say(m);
        }
        return 1;
    }
    if (key == PN_K_ENTER || key == ' ') {
        /* only the checker the arrow keys picked during this turn */
        if (!B.aimed || !B.kbd[0]) { tb_say("Pick a checker with the arrow keys first, then press Enter."); return 1; }
        if (!B.sel[0]) {
            char m[120];
            s_cpy(B.sel, B.kbd, 8);
            n = moves_from(B.sel, idx);
            if (n) s_cpy(B.kbd, B.moves[idx[0]], 8);
            s_fmt(m, sizeof m, "Picked %s. The arrows choose where it goes, and Enter moves it. To %s", where(B.sel), where(strchr(B.kbd, '-') + 1));
            tb_say(m);
            return 1;
        }
        if (strchr(B.kbd, '-')) { char tok[12]; s_cpy(tok, B.kbd, sizeof tok); play(tok); return 1; }
    }
    if (key == PN_K_ESC && (B.sel[0] || B.held)) { put_back(); tb_cursor(PF_CUR_DEFAULT); return 1; }
    (void)mods;
    return 0;
}

/* ---- the actions around the board -------------------------------------------------------------------------- */
enum { A_ROLL = 1, A_DOUBLE, A_TAKE, A_DROP, A_ACCEPT, A_REJECT, A_UNDO, A_DONE, A_OFFER, A_OFF1, A_OFF2, A_OFF3, A_CANCEL };
static int bg_actions(g_action *a, char *line, int size) {
    int n = 0, me = tb_seat(), mine = tb_my_turn();
    char t[64];
    line[0] = 0;
    if (B.match) {
        s_fmt(line, size, "Match to %d: %s %d, %s %d. Game %d%s.", B.match, tb_name(0), B.score[0], tb_name(1), B.score[1], B.game,
              B.crawford ? ", the Crawford game, with no doubling" : "");
    }
    if (B.cube > 1) {
        s_fmt(t, sizeof t, " The cube is at %d%s%s.", B.cube, B.owner >= 0 ? ", " : "", B.owner < 0 ? "" : B.owner == me ? "yours" : "");
        if (B.owner >= 0 && B.owner != me) { s_cat(t, "", sizeof t); s_fmt(t, sizeof t, " The cube is at %d, %s's.", B.cube, tb_name(B.owner)); }
        s_cat(line, line[0] ? t : t + 1, size);
    }
    if (me < 0 || tb_over()) return 0;
    if (B.offer_menu) {
        g_act(a, &n, A_OFF1, "Resign a single game", GA_PLAIN, 1);
        g_act(a, &n, A_OFF2, "Resign a gammon", GA_PLAIN, 1);
        g_act(a, &n, A_OFF3, "Resign a backgammon", GA_PLAIN, 1);
        g_act(a, &n, A_CANCEL, "Cancel", GA_PLAIN, 1);
        return n;
    }
    if (mine && s_eq(B.phase, "roll")) {
        g_act(a, &n, A_ROLL, "Roll", GA_PRIMARY, 1);
        if (B.cube_ok[me]) { s_fmt(t, sizeof t, "Double to %d", B.cube * 2); g_act(a, &n, A_DOUBLE, t, GA_PLAIN, 1); }
    } else if (mine && s_eq(B.phase, "take")) {
        s_fmt(t, sizeof t, "%s doubles to %d.", tb_name(1 - me), B.cube * 2);
        if (line[0]) s_cat(line, " ", size);
        s_cat(line, t, size);
        g_act(a, &n, A_TAKE, "Take", GA_PRIMARY, 1);
        g_act(a, &n, A_DROP, "Drop", GA_DANGER, 1);
    } else if (mine && s_eq(B.phase, "resign") && B.offer_seat >= 0) {
        s_fmt(t, sizeof t, "%s offers to resign: %s, %d point%s.", tb_name(B.offer_seat), B.offer_kind, B.offer_points, B.offer_points == 1 ? "" : "s");
        if (line[0]) s_cat(line, " ", size);
        s_cat(line, t, size);
        g_act(a, &n, A_ACCEPT, "Accept", GA_PRIMARY, 1);
        g_act(a, &n, A_REJECT, "Reject", GA_PLAIN, 1);
    } else if (mine && s_eq(B.phase, "move")) {
        g_act(a, &n, A_DONE, "Done", B.done ? GA_PRIMARY : GA_PLAIN, B.done);
        g_act(a, &n, A_UNDO, "Undo", GA_PLAIN, 1);
    }
    if (B.phase[0] && !s_eq(B.phase, "over") && !s_eq(B.phase, "resign") && !s_eq(B.phase, "take"))
        g_act(a, &n, A_OFFER, "Offer to resign", GA_SMALL, 1);
    return n;
}
static void bg_act(int id) {
    switch (id) {
    case A_ROLL: cmd("roll"); break;
    case A_DOUBLE: cmd("double"); break;
    case A_TAKE: cmd("take"); break;
    case A_DROP: cmd("drop"); break;
    case A_ACCEPT: cmd("accept"); break;
    case A_REJECT: cmd("reject"); break;
    case A_UNDO: undo(); break;
    case A_DONE: finish(); break;
    case A_OFFER: B.offer_menu = 1; break;
    case A_OFF1: B.offer_menu = 0; cmd("resign-single"); break;
    case A_OFF2: B.offer_menu = 0; cmd("resign-gammon"); break;
    case A_OFF3: B.offer_menu = 0; cmd("resign-backgammon"); break;
    case A_CANCEL: B.offer_menu = 0; break;
    }
    tb_redraw();
}

static void list_steps(char *out, int size) {
    int i;
    for (i = 0; i < B.nmoves; i++) {
        char t[24];
        const char *dash = strchr(B.moves[i], '-');
        char from[8];
        int len = dash ? (int)(dash - B.moves[i]) : 0;
        if (len <= 0 || len > 7) continue;
        memcpy(from, B.moves[i], (size_t)len); from[len] = 0;
        s_fmt(t, sizeof t, "%s%s to %s", i ? ", " : "", where(from), where(dash + 1));
        s_cat(out, t, size);
    }
}
static void bg_hint(char *out, int size) {
    out[0] = 0;
    if (AU.kind) { auto_text(out, size); return; }
    if (s_eq(B.phase, "roll")) s_cpy(out, "Your turn: roll the dice", size);
    else if (s_eq(B.phase, "take")) s_cpy(out, "Take or drop the double", size);
    else if (s_eq(B.phase, "resign")) s_cpy(out, "Accept or reject the offer", size);
    else if (s_eq(B.phase, "move")) {
        if (B.done || !B.nmoves) s_cpy(out, "Done, or undo a step", size);
        else if (B.held) s_cpy(out, "Click a marked place to drop it", size);
        else if (B.ndice) {
            int i;
            s_cpy(out, "Move ", size);
            for (i = 0; i < B.ndice; i++) { s_cati(out, B.dice[i], size); if (i < B.ndice - 1) s_cat(out, i == B.ndice - 2 ? " and " : ", ", size); }
        }
    }
}
static void bg_status(char *out, int size) {
    out[0] = 0;
    if (!tb_my_turn()) return;
    if (AU.kind) { auto_text(out, size); return; }
    if (s_eq(B.phase, "roll")) s_cpy(out, "Roll the dice, or double.", size);
    else if (s_eq(B.phase, "take")) s_cpy(out, "Take or drop the double.", size);
    else if (s_eq(B.phase, "move")) {
        if (B.nmoves) {
            int i;
            s_cpy(out, "Dice ", size);
            for (i = 0; i < B.ndice; i++) { s_cati(out, B.dice[i], size); if (i < B.ndice - 1) s_cat(out, " and ", size); }
            s_cat(out, ". Steps: ", size);
            list_steps(out, size);
            s_cat(out, ".", size);
        } else if (B.done) s_cpy(out, "Press Done to finish the turn.", size);
    }
}

/* ---- the board's painting ------------------------------------------------------------------------------------- */
static float pk;                /* pixels a board unit, while painting */
static int pmirror;
static float PX(float x) { return (pmirror ? W - x : x) * pk; }
static void prect(pn_image *im, float x0, float y0, float x1, float y1, const pn_paint *p) {
    float a = PX(x0), b = PX(x1);
    pn_fill_rect(im, a < b ? a : b, y0 * pk, (a < b ? b - a : a - b), (y1 - y0) * pk, p);
}
static void pframe(pn_image *im, float x0, float y0, float x1, float y1, float lw, unsigned c, float alpha) {
    pn_paint p = pn_solid(c, alpha);
    prect(im, x0, y0, x1, y0 + lw, &p); prect(im, x0, y1 - lw, x1, y1, &p);
    prect(im, x0, y0, x0 + lw, y1, &p); prect(im, x1 - lw, y0, x1, y1, &p);
}
static void paint_board(pn_image *im, void *ctx) {
    float w = (float)im->w;
    int i, c;
    pn_paint g;
    pn_path p;
    (void)ctx;
    pk = w / W; pmirror = mirror();
    /* the wooden frame, with a grain */
    g = pn_linear(0, 0, W * pk, H * pk, WOOD2, 1, WOOD, 1);
    pn_fill_rect(im, 0, 0, (float)im->w, (float)im->h, &g);
    for (i = 0; i < 140; i++) {
        float y = (float)i / 140 * H + (float)sin(i * 1.7) * 0.05f, x;
        pn_paint gr = pn_solid(0x2a1608, 0.09f);
        pn_path_begin(&p);
        for (x = 0; x <= W + 0.01f; x += 0.5f) pn_path_point(&p, x * pk, (y + (float)sin(x * 0.7f + i) * 0.04f - 0.01f) * pk);
        for (x = W; x >= -0.01f; x -= 0.5f) pn_path_point(&p, x * pk, (y + (float)sin(x * 0.7f + i) * 0.04f + 0.01f) * pk);
        pn_path_close(&p);
        pn_fill(im, &p, &gr);
    }
    /* the two fields of felt */
    for (i = 0; i < 2; i++) {
        float f0 = i ? BAR_R : FIELD_L, f1 = i ? BAR_R + 6 : BAR_L, cx = PX((f0 + f1) / 2);
        pn_paint fg = pn_radial(cx, H / 2 * pk, 0.5f * pk, 6.5f * pk, 0x24694f, 1, 0x174636, 1);
        prect(im, f0, TOP, f1, BOT, &fg);
        pframe(im, f0, TOP, f1, BOT, 0.05f, 0x000000, 0.45f);
    }
    /* felt speckle */
    for (i = 0; i < 2600; i++) {
        float sx = FIELD_L + (float)((i * 97) % 1301) / 1301 * (BAR_R + 6 - FIELD_L), sy = TOP + (float)((i * 61) % 977) / 977 * (BOT - TOP);
        pn_paint sp = pn_solid(i % 2 ? 0xffffff : 0x000000, 0.06f);
        if (sx > BAR_L && sx < BAR_R) continue;
        prect(im, sx, sy, sx + 0.025f, sy + 0.025f, &sp);
    }
    /* the points, alternating */
    for (c = 0; c < 12; c++) {
        float cx = col_x(c);
        int top;
        for (top = 0; top < 2; top++) {
            int dark = (c + top) % 2 == 0;
            float base = top ? TOP : BOT, tip = top ? TOP + PLEN : BOT - PLEN;
            unsigned col = dark ? 0x183a2f : 0xeadcc0;
            pn_paint pg = pn_linear(0, base * pk, 0, tip * pk, col, 1, gx_shade(col, dark ? 0.08f : -0.1f), 1);
            pn_paint edge = pn_solid(0x000000, 0.25f);
            pn_path_begin(&p);
            pn_path_point(&p, PX(cx - 0.48f), base * pk); pn_path_point(&p, PX(cx + 0.48f), base * pk); pn_path_point(&p, PX(cx), tip * pk);
            pn_path_close(&p);
            pn_fill(im, &p, &pg);
            pn_path_begin(&p);
            pn_path_line(&p, PX(cx - 0.48f), base * pk, PX(cx), tip * pk, 0.02f * pk);
            pn_path_line(&p, PX(cx + 0.48f), base * pk, PX(cx), tip * pk, 0.02f * pk);
            pn_fill(im, &p, &edge);
        }
    }
    /* the bar and the trays */
    {
        pn_paint bg = pn_linear(PX(BAR_L), 0, PX(BAR_R), 0, 0x4a2f1b, 1, 0x4a2f1b, 1);
        pn_paint_stop(&bg, 0.5f, WOOD2, 1);
        prect(im, BAR_L, 0, BAR_R, H, &bg);
    }
    for (i = 0; i < 2; i++) {
        float t0 = i ? H / 2 + 0.15f : TOP, t1 = i ? BOT : H / 2 - 0.15f;
        pn_paint tr = pn_solid(0x163d31, 1);
        prect(im, TRAY_L, t0, TRAY_R, t1, &tr);
        pframe(im, TRAY_L, t0, TRAY_R, t1, 0.05f, 0x000000, 0.5f);
    }
    /* the points' numbers, from this player's side */
    for (c = 0; c < 12; c++) {
        char n[4];
        int t = 13 + c, b = 12 - c;
        s_fmt(n, sizeof n, "%d", viewer() == 1 ? 25 - t : t);
        tx_paint(im, n, PX(col_x(c)), TOP / 2 * pk, 0.24f * pk * 1.3f, 600, 0xe6c98f, 1);
        s_fmt(n, sizeof n, "%d", viewer() == 1 ? 25 - b : b);
        tx_paint(im, n, PX(col_x(c)), (BOT + (H - BOT) / 2) * pk, 0.24f * pk * 1.3f, 600, 0xe6c98f, 1);
    }
}

/* ---- the dice as drawn: each with whether its number was used ------------------------------------------------ */
typedef struct { int n, used; } die_t;
static int dice_shown(die_t *out) {
    int k = 0, i, left[4], nl = B.ndice, same;
    int *dv = B.dice_vals;
    if (!B.have_dice) return 0;
    if (dv[0] == dv[1] && B.dice_seat != -1) { for (i = 0; i < 4; i++) { out[k].n = dv[0]; out[k++].used = 0; } }
    else { out[0].n = dv[0]; out[0].used = 0; out[1].n = dv[1]; out[1].used = 0; k = 2; }
    /* the dice still to play (D) matched to the dice rolled by their pips: a die not matched was used */
    same = B.has_rolled && ((dv[0] < dv[1] ? dv[0] : dv[1]) == (B.rolled[0] < B.rolled[1] ? B.rolled[0] : B.rolled[1])) &&
           ((dv[0] > dv[1] ? dv[0] : dv[1]) == (B.rolled[0] > B.rolled[1] ? B.rolled[0] : B.rolled[1]));
    if (same && s_eq(B.phase, "move")) {
        for (i = 0; i < nl; i++) left[i] = B.dice[i];
        for (i = k - 1; i >= 0; i--) {
            int j, at = -1;
            for (j = 0; j < nl; j++) if (left[j] == out[i].n) { at = j; break; }
            if (at >= 0) { left[at] = left[nl - 1]; nl--; } else out[i].used = 1;
        }
    }
    /* the steps played back since the roll gray their dice one at a time, ahead of the view that says so */
    for (i = 0; i < B.nev_used; i++) {
        int j, best = -1;
        for (j = 0; j < k; j++) if (!out[j].used && out[j].n >= B.ev_used[i] && (best < 0 || out[j].n < out[best].n)) best = j;
        if (best >= 0) out[best].used = 1;
    }
    return k;
}

/* ---- the scene ------------------------------------------------------------------------------------------------ */
static gx_item *box(g_scene *sc, float x, float y, float z, float w, float h, float d, float r, unsigned c) {
    gx_item *it = g_item(sc, GX_BOX);
    it->x = x; it->y = y; it->z = z; it->w = w; it->h = h; it->d = d; it->r = r; it->a = c;
    return it;
}
static void quad(g_scene *sc, float x, float y, float z, float w, float h, int shape, unsigned c, float alpha) {
    gx_item *it = g_item(sc, GX_QUAD);
    it->x = x; it->y = y; it->z = z; it->w = w; it->h = h; it->shape = shape; it->a = c; it->alpha = alpha;
}
/* one checker, or a slice in the tray; num, when not 0, is painted on it */
static void checker(g_scene *sc, int seat, pos_t p, float z, int num) {
    static char nums[64][4];
    static int k;
    gx_item *it;
    if (p.slab) { box(sc, p.x, p.y, 0, 1.15f, 0.25f, 0.3f, 0.1f, SEAT[seat]); return; }
    it = g_item(sc, GX_SHADOW); it->x = p.x; it->y = p.y; it->r = R * (1 + z * 0.15f); it->alpha = 0.75f - (z * 0.3f < 0.4f ? z * 0.3f : 0.4f);
    it = g_item(sc, GX_DISC);
    it->x = p.x; it->y = p.y; it->z = z; it->r = R; it->h = CH; it->a = SEAT[seat]; it->kind = 1; it->ink = RIM[seat];
    if (num) { k = (k + 1) & 63; s_fmt(nums[k], 4, "%d", num); it->text = nums[k]; it->ink2 = INK[seat]; }
}

static int animating_now;
static void bg_frame(double now, g_scene *sc) {
    gx_item *it;
    model_t *m = &B.shown;
    int i, anim = 0, start = sc->n;
    static char bkey[24];
    sc->view.w = W; sc->view.h = H; sc->view.tilt = 20; sc->view.pad = 0.15f; sc->view.z = 0.8f;
    sc->bg = 0x121519;
    s_fmt(bkey, sizeof bkey, "bg%d%s", viewer(), mirror() ? "m" : "");
    it = g_item(sc, GX_BOARD); it->w = W; it->h = H; it->d = 0.5f; it->b = 0x3c2615; it->key = bkey; it->paint = paint_board;
    /* the frame's raised rim and the bar, for depth */
    box(sc, W / 2, 0.06f, 0, W, 0.12f, 0.3f, 0.05f, WOOD);
    box(sc, W / 2, H - 0.06f, 0, W, 0.12f, 0.3f, 0.05f, WOOD);
    box(sc, 0.06f, H / 2, 0, 0.12f, H, 0.3f, 0.05f, WOOD);
    box(sc, W - 0.06f, H / 2, 0, 0.12f, H, 0.3f, 0.05f, WOOD);
    box(sc, (BAR_L + BAR_R) / 2, H / 2, 0, BAR_R - BAR_L, H, 0.3f, 0.06f, WOOD2);
    box(sc, (BAR_R + 6 + TRAY_L) / 2, H / 2, 0, TRAY_L - BAR_R - 6, H, 0.3f, 0.04f, WOOD);
    /* marks: which checkers can move, and where the picked one may go */
    if (can_move()) {
        char srcs[24][8];
        int ns = 0, k, n;
        for (i = 0; i < B.nmoves; i++) {
            char s[8];
            const char *dash = strchr(B.moves[i], '-');
            int len = dash ? (int)(dash - B.moves[i]) : 0;
            if (len <= 0 || len > 7) continue;
            memcpy(s, B.moves[i], (size_t)len); s[len] = 0;
            for (k = 0; k < ns && !s_eq(srcs[k], s); k++) {}
            if (k == ns) s_cpy(srcs[ns++], s, 8);
        }
        for (k = 0; k < ns; k++) {
            char key[8];
            pos_t tp;
            int hl = s_eq(srcs[k], B.sel) || s_eq(srcs[k], B.hover) || (!B.sel[0] && s_eq(srcs[k], B.kbd));
            if (s_eq(srcs[k], "bar")) s_fmt(key, 8, "bar%d", tb_seat()); else s_fmt(key, 8, "p%s", srcs[k]);
            tp = top_pos(m, key);
            quad(sc, tp.x, tp.y, tp.z + CH + 0.01f, 2 * R * 1.25f, 2 * R * 1.25f, GX_RING, hl ? 0xffd27a : 0xe3a83c, hl ? 0.95f : 0.55f);
        }
        if (B.sel[0]) {
            plan_t pl[8];
            n = plans_from(B.sel, pl, 8);
            for (k = 0; k < n; k++) {
                const char *to = pl[k].to;
                int kb = (pl[k].n == 1 && s_eq(pl[k].tok[0], B.kbd)) || (B.over[0] && s_eq(to, B.over));
                float big = kb ? 1.3f : 1;
                if (s_eq(to, "off")) {
                    quad(sc, (TRAY_L + TRAY_R) / 2, (H / 2 + BOT) / 2 + 0.1f, 0.02f, TRAY_R - TRAY_L - 0.1f, BOT - H / 2 - 0.3f, GX_ROUND, MARK_RING,
                         kb ? 0.5f : 0.3f);
                } else {
                    char key[8];
                    int around;
                    pos_t p;
                    s_fmt(key, 8, "p%s", to);
                    p = dest_mark(m, key, &around);
                    if (around) {
                        quad(sc, p.x, p.y, 0.01f, 2 * R * (MARK_AROUND + 0.2f) * big, 2 * R * (MARK_AROUND + 0.2f) * big, GX_RING, MARK_DOT, 0.9f);
                        quad(sc, p.x, p.y, 0.012f, 2 * R * MARK_AROUND * big, 2 * R * MARK_AROUND * big, GX_RING, MARK_RING, 0.95f);
                    } else {
                        quad(sc, p.x, p.y, 0.01f, 1.35f * R * big, 1.35f * R * big, GX_RING, MARK_RING, 0.95f);
                        quad(sc, p.x, p.y, 0.012f, 1.1f * R * big, 1.1f * R * big, GX_DOT, MARK_DOT, 0.9f);
                    }
                }
            }
        }
    }
    /* the stacks */
    {
        char keys[28][8];
        int seats[28], ns = 0, s;
        for (i = 1; i <= 24; i++) if (m->pts[i - 1]) { s_fmt(keys[ns], 8, "p%d", i); seats[ns++] = m->pts[i - 1] > 0 ? 0 : 1; }
        for (s = 0; s < 2; s++) {
            if (m->bar[s]) { s_fmt(keys[ns], 8, "bar%d", s); seats[ns++] = s; }
            if (m->off[s]) { s_fmt(keys[ns], 8, "off%d", s); seats[ns++] = s; }
        }
        for (s = 0; s < ns; s++) {
            const char *key = keys[s];
            int n = count(m, key), rest, k, f, lifted = 0;
            pos_t lift;
            memset(&lift, 0, sizeof lift);
            /* the top checker, while it flies in or is dragged away, is drawn apart from its stack */
            for (f = 0; f < B.nfly; f++) if (s_eq(B.fly[f].key, key)) {
                double t = (now - B.fly[f].start) / B.fly[f].dur;
                pos_t place = stack_pos(key, room_shown(key, n) - 1, n);
                if (t >= 1) { B.fly[f] = B.fly[--B.nfly]; f--; continue; }
                anim = 1;
                {
                    float e = ease((float)(t > 0 ? t : 0));
                    lift.x = B.fly[f].x + (place.x - B.fly[f].x) * e; lift.y = B.fly[f].y + (place.y - B.fly[f].y) * e;
                    lift.z = (float)sin(3.14159f * (t > 0 ? t : 0)) * 1.1f; lift.slab = place.slab;
                    lifted = 1;
                }
            }
            if ((B.dragging || B.held) && B.drag_from[0] && ((s_eq(B.drag_from, "bar") && key[0] == 'b' && (int)s_num(key + 3) == tb_seat()) ||
                (key[0] == 'p' && s_eq(B.drag_from, key + 1))) &&
                (B.held || (float)sqrt((B.dx - B.sx) * (B.dx - B.sx) + (B.dy - B.sy) * (B.dy - B.sy)) > 0.3f)) {
                if (B.held && !B.hov) {
                    /* held with no mouse to follow, as on a touch screen: the checker stands lifted where it was */
                    lift = stack_pos(key, room_shown(key, n) - 1, n); lift.z += 0.35f;
                } else { lift.x = B.dx; lift.y = B.dy; lift.z = 0.7f; lift.slab = 0; }
                lifted = 1;
            }
            rest = lifted ? n - 1 : n;
            k = room_shown(key, rest);
            for (i = 0; i < k; i++) {
                pos_t p = stack_pos(key, i, rest);
                /* a column too tall to show: its last checker carries how many it stands for */
                checker(sc, seats[s], p, p.z, i == k - 1 ? overflow_number(rest, k) : 0);
            }
            if (lifted) checker(sc, seats[s], lift, lift.z, 0);
        }
    }
    /* the dice, on the side of the player who rolled them */
    {
        die_t dd[4];
        int nd = dice_shown(dd), side = B.dice_seat == -1 ? 0 : B.dice_seat == viewer() ? 1 : -1;
        double dt = B.dice_dur > 0 ? (now - B.dice_start) / B.dice_dur : 1;
        if (dt < 1) anim = 1;
        for (i = 0; i < nd; i++) {
            float cx = side < 0 ? (FIELD_L + BAR_L) / 2 : side > 0 ? (BAR_R + BAR_R + 6) / 2 : (i ? (BAR_R + BAR_R + 6) / 2 : (FIELD_L + BAR_L) / 2);
            float off = nd == 4 ? (i - 1.5f) * 0.8f : side ? (i - 0.5f) * 0.95f : 0, tx = cx + off, ty = H / 2, size = nd == 4 ? 0.58f : 0.66f;
            float q[4], x = tx, y = ty, z = 0;
            gx_die_face(dd[i].n, i % 2 ? 0.25f : -0.18f, q);
            if (dt < 1 && i < 2) {
                float e = ease((float)dt), sq[4], o[4];
                gx_quat(B.axis[i][0], B.axis[i][1], B.axis[i][2], (1 - e) * (8 + B.spin[i]), sq);
                gx_qmul(sq, q, o); memcpy(q, o, sizeof q);
                x = tx + (1 - e) * (side < 0 ? -2.5f : 2.5f); y = ty + (1 - e) * (i ? 1.2f : -1.0f);
                z = (float)fabs(sin(dt * 3.14159 * 3)) * (float)(1 - dt) * 1.4f;
            } else if (dt < 1) continue;
            it = g_item(sc, GX_SHADOW); it->x = x; it->y = y; it->r = size * 0.6f; it->alpha = 0.7f;
            it = g_item(sc, GX_DIE); it->x = x; it->y = y; it->z = z; it->w = size; memcpy(it->q, q, sizeof q);
            it->ink = 0x1d1d1d; it->a = dd[i].used ? 0x9d978b : 0xf7f3ea;
        }
    }
    /* the countdown before the automatic roll, as a number on the player's side where the dice come, when the cube may be offered */
    if (AU.kind == AU_ROLL && B.cube_ok[viewer()]) {
        static char count[4];
        float cx = (BAR_R + BAR_R + 6) / 2;
        s_fmt(count, sizeof count, "%d", auto_left(now));
        quad(sc, cx, H / 2, 0.05f, 1.1f, 1.1f, GX_ROUND, 0x14110d, 0.8f);
        it = g_item(sc, GX_TEXT); it->x = cx; it->y = H / 2 + 0.05f; it->z = 0.08f; it->text = count; it->size = 0.65f; it->a = 0xf4efe5; it->align = GX_CENTER;
    }
    /* the doubling cube: on the bar showing its value, or on its owner's side */
    {
        static const int FACE[] = {0, 1, 2, 0, 3, 0, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0, 5};
        int v = B.cube > 0 ? B.cube : 1, face = v == 64 || v == 1 ? 1 : v == 32 ? 4 : v <= 16 ? FACE[v] : 1;
        float cy = B.owner < 0 ? H / 2 : B.owner == viewer() ? BOT - 0.9f : TOP + 0.9f, q[4];
        if (!face) face = 1;
        it = g_item(sc, GX_SHADOW); it->x = (BAR_L + BAR_R) / 2; it->y = cy; it->r = 0.4f;
        gx_die_face(face, B.owner == viewer() ? 0 : B.owner < 0 ? 3.14159f / 2 : 3.14159f, q);
        it = g_item(sc, GX_DIE); it->kind = 1; it->x = (BAR_L + BAR_R) / 2; it->y = cy; it->z = 0.3f; it->w = 0.7f; memcpy(it->q, q, sizeof q);
        it->ink = 0x2a1a0e; it->a = 0xefe3c8;
    }
    animating_now = anim;
    if (mirror()) for (i = start; i < sc->n; i++) if (sc->items[i].t != GX_BOARD) sc->items[i].x = W - sc->items[i].x;
}

/* where the places are on the surface, in points, for the tests: "point n" for each of the 24 points (absolute numbers, as
 * in the steps), "bar" and "off", each where a checker is picked up or dropped */
int bg_spots(char *out, int size) {
    int p, o = 0, c;
    float px, py, bx;
    out[0] = 0;
    for (p = 1; p <= 24 && o < size - 40; p++) {
        c = column(p);
        bx = col_x(c);
        gx_project(mirror() ? W - bx : bx, is_top(p) ? 2.0f : 9.6f, 0, &px, &py);
        o += s_fmt(out + o, size - o, "point %d %d %d\n", p, (int)(px + 0.5f), (int)(py + 0.5f));
    }
    gx_project(mirror() ? W - (BAR_L + BAR_R) / 2 : (BAR_L + BAR_R) / 2, H / 2, 0, &px, &py);
    o += s_fmt(out + o, size - o, "bar %d %d\n", (int)(px + 0.5f), (int)(py + 0.5f));
    gx_project(mirror() ? W - (TRAY_L + TRAY_R) / 2 : (TRAY_L + TRAY_R) / 2, (H / 2 + BOT) / 2, 0, &px, &py);
    o += s_fmt(out + o, size - o, "off %d %d\n", (int)(px + 0.5f), (int)(py + 0.5f));
    /* "checker key i w" for each checker drawn on a point or the bar ("w" for seat 0, "r" for seat 1), where the middle of
     * its top is, counted from the edge of its stack */
    {
        int seat, k, i, n;
        char key[8];
        for (k = 0; k < 26; k++) for (seat = 0; seat < 2; seat++) {
            if (k < 24) { if (!(B.shown.pts[k] * (seat ? -1 : 1) > 0)) continue; s_fmt(key, 8, "p%d", k + 1); }
            else if (k == 24 + seat) s_fmt(key, 8, "bar%d", seat);
            else continue;
            n = count(&B.shown, key);
            for (i = 0; i < room_shown(key, n) && o < size - 60; i++) {
                pos_t c = stack_pos(key, i, n);
                gx_project(mirror() ? W - c.x : c.x, c.y, c.z + CH, &px, &py);
                o += s_fmt(out + o, size - o, "checker %s %d %s %d %d\n", key, i, seat ? "r" : "w", (int)(px + 0.5f), (int)(py + 0.5f));
            }
        }
    }
    /* "mark point x y radius" for each point that the picked checker may go to: where its mark is drawn and how far the mark
     * reaches from there, in points */
    if (B.sel[0]) {
        plan_t pl[8];
        int np = plans_from(B.sel, pl, 8), k;
        for (k = 0; k < np; k++) {
            char key[8];
            int around;
            float qx, qy;
            pos_t c;
            if (s_eq(pl[k].to, "off") || o >= size - 60) continue;
            s_fmt(key, 8, "p%s", pl[k].to);
            c = dest_mark(&B.shown, key, &around);
            gx_project(mirror() ? W - c.x : c.x, c.y, 0, &px, &py);
            gx_project(mirror() ? W - c.x - mark_radius(around, 1) : c.x + mark_radius(around, 1), c.y, 0, &qx, &qy);
            o += s_fmt(out + o, size - o, "mark %s %d %d %d\n", pl[k].to, (int)(px + 0.5f), (int)(py + 0.5f), (int)(fabs(qx - px) + 0.5f));
        }
    }
    return o;
}
static void bg_tick(void) { auto_update(); }
static void bg_input(void) { auto_stop(); }
static int bg_animating(double now) { (void)now; return animating_now || B.nfly > 0; }
static unsigned bg_seat_color(int s) { return s >= 0 && s < 2 ? SEAT[s] : 0; }
static void bg_palette(void) { tb_redraw(); }

const game_def g_backgammon = {"backgammon/1", "Backgammon", bg_open, bg_close, bg_view, bg_event, bg_describe, bg_frame, bg_animating,
                               bg_pointer, bg_key, bg_status, bg_hint, bg_actions, bg_act, bg_seat_color, 0, bg_palette, 0, bg_event_ms, bg_tick, bg_input};
