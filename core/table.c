/* ParlorNet Play's core: a table. The board takes the screen but a small margin. Around it are the players with their
 * scores and clocks, a line saying whose move it is at the board's top edge, and the game's actions. On a wide
 * screen they lie over the board's corners, where the perspective leaves the screen empty, or stand in columns beside
 * the board where the corners will not do. On a tall screen, or on one that is only a little wider than it is tall, they are in slim strips
 * over and under the board, so the layout follows a phone as it turns. The table talk is in a window that opens from the chat button, which counts
 * the messages that came while it was closed. Leaving a
 * table never resigns: the seat waits and the turn clock runs. Resign is in the table's menu and asks first.
 *
 * The table asks for new events (EVENTS) every second while it shows, and the reply carries the board when
 * something happened. The table keeps its own number, the last event it has. A move's reply carries its events and
 * the board at once. The turn records (the TURN events) say which program and machine each turn was played with,
 * and those go under the move's line in the table talk. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"
#include "lists.h"
#include "game.h"
#include "confetti.h"

static const char *BOTS[4] = {"bot", "bot1", "bot2", "bot3"};

#define LOG_MAX 200
typedef struct {
    char text[160], via[100];
    int say, chat_seat, move;
    long seq;
} log_line;

#define ITEMS 4000

static struct {
    char tid[12], key[24];
    int gen, open, seat, seats, over, started, busy, was_mine, closed, soon, tab_changed;
    int over_pending, end_view, view_seq;     /* the end of the game waits for the last move to be seen */
    int won;                    /* the end that is waiting was a win for this player, who gets confetti when it is announced */
    long seq;
    char names[8][16], clients[8][80], pending[8][16];
    int npending;
    lst_table tab;
    int have_tab;
    tb_common c;
    const game_def *g;
    log_line log[LOG_MAX];
    int nlog, unread, said;
    int last_join;              /* the log line of the JOIN just logged, for the CLIENT after it, or -1 */
    int last_join_seat;
    long turn_seq;
    /* windows */
    int chat_up, menu_up;
    ui_field_t say_f, invite_f;
    float chat_h, log_scrolled;
    int phr_open;               /* in preset mode, the list of phrases is open */
    char cmd_msg[300];          /* what the server said to this player alone about a typed command */
    int log_follow;
    ui_rect board;
    int board_id;
} T;

static gx_item items[ITEMS];

/* ---- the games ----------------------------------------------------------------------------------------------- */
const game_def *game_for(const char *key) {
    static const game_def *ALL[] = {&g_reversi, &g_backgammon, &g_gridwords, &g_cannonfire, &g_rummytile};
    int i;
    for (i = 0; i < (int)(sizeof ALL / sizeof ALL[0]); i++) if (s_eq(ALL[i]->key, key)) return ALL[i];
    return 0;
}

gx_item *g_item(g_scene *sc, int type) {
    static gx_item spare;
    gx_item *it = sc->n < sc->max ? &sc->items[sc->n++] : &spare;
    memset(it, 0, sizeof *it);
    it->t = type;
    return it;
}
g_action *g_act(g_action *list, int *n, int id, const char *label, int kind, int enabled) {
    static g_action spare;
    g_action *a = *n < GA_ACTIONS ? &list[(*n)++] : &spare;
    memset(a, 0, sizeof *a);
    a->id = id; a->kind = kind; a->enabled = enabled;
    s_cpy(a->label, label, sizeof a->label);
    return a;
}

/* ---- what the table offers a game ----------------------------------------------------------------------------- */
const char *tb_tid(void) { return T.tid; }
const char *tb_key(void) { return T.key; }
int tb_seat(void) { return T.seat; }
int tb_seats(void) { return T.seats; }
const char *tb_name(int s) {
    static char n[4][16];
    static int k;
    if (s >= 0 && s < 8 && T.names[s][0] && !s_eq(T.names[s], "-")) return T.names[s];
    k = (k + 1) & 3;
    s_fmt(n[k], 16, "seat %d", s + 1);
    return n[k];
}
int tb_my_turn(void) { return T.seat >= 0 && !T.over && T.c.turn == T.seat; }
int tb_over(void) { return T.over; }
int tb_started(void) { return T.started; }
const tb_common *tb_common_of(void) { return &T.c; }
void tb_say(const char *t) { pf_say(t); }
void tb_toast(const char *t, int good) { ui_toast(t, good); }
void tb_sound(int w) { app_sound(w); }
int tb_motion(void) { return app_motion(); }
void tb_redraw(void) { pf_redraw(); }
int tb_board_focused(void) { return ui_focused() == T.board_id; }
int tb_bg_left(void) { return A.bg_left; }
void tb_wake(int ms) { pf_timer(T_GAME, ms < 1 ? 1 : ms); }
int tb_auto_turn(void) { return A.auto_turn; }
void tb_at(float px, float py, float z, float *bx, float *by) { gx_unproject(px, py, z, bx, by); }
void tb_cursor(int shape) { ui_cursor(shape); }
void tb_ask_letter(void (*fn)(char)) { app_ask_letter(fn); }
int tb_store_get(const char *what, char *out, int size) {
    char k[64];
    s_fmt(k, sizeof k, "%s:%s", what, T.tid);
    return pf_store_get(k, out, size);
}
void tb_store_set(const char *what, const char *value) {
    char k[64];
    s_fmt(k, sizeof k, "%s:%s", what, T.tid);
    pf_store_set(k, value);
}
/* The values kept for each table (what:tid) are never read again once the table is long over. This one keeps a list of the tables
 * that have one, the newest last, and deletes the oldest values past keep. The list is kept as the value what.recent. */
#define RECENT_TABLES 12
void tb_store_recent(const char *what, int keep) {
    char k[40], list[RECENT_TABLES * 13 + 16], rest[sizeof list], v[24];
    int n = 0, i, o = 0;
    char ids[RECENT_TABLES + 2][12];
    s_fmt(k, sizeof k, "%s.recent", what);
    list[0] = 0;
    pf_store_get(k, list, sizeof list);
    /* the tables, oldest first, without this one */
    for (i = 0; list[i] && n < RECENT_TABLES; ) {
        int len = 0;
        while (list[i] && list[i] != ',' && len < 11) ids[n][len++] = list[i++];
        ids[n][len] = 0;
        while (list[i] && list[i] != ',') i++;
        if (list[i] == ',') i++;
        if (len && !s_eq(ids[n], T.tid)) n++;
    }
    if (n >= RECENT_TABLES) n = RECENT_TABLES - 1;
    s_cpy(ids[n++], T.tid, sizeof ids[0]);
    if (keep > RECENT_TABLES) keep = RECENT_TABLES;
    for (i = 0; i < n - keep; i++) {
        s_fmt(v, sizeof v, "%s:%s", what, ids[i]);
        pf_store_set(v, 0);
    }
    rest[0] = 0;
    for (i = n - keep > 0 ? n - keep : 0; i < n; i++) {
        if (o) s_cat(rest, ",", sizeof rest);
        s_cat(rest, ids[i], sizeof rest);
        o = 1;
    }
    pf_store_set(k, rest);
}

/* ---- the table talk ------------------------------------------------------------------------------------------ */
static void log_add(const char *text, int say, int chat_seat, long seq, int move) {
    log_line *l;
    if (T.nlog == LOG_MAX) { memmove(T.log, T.log + 1, sizeof T.log[0] * (LOG_MAX - 1)); T.nlog--; if (T.last_join >= 0) T.last_join--; }
    l = &T.log[T.nlog++];
    memset(l, 0, sizeof *l);
    s_cpy(l->text, text, sizeof l->text);
    l->say = say; l->chat_seat = chat_seat; l->seq = seq; l->move = move;
    T.log_follow = 1;
}

/* the status in plain words: the server's line for a staged turn names its requests */
static void plain_status(const char *in, char *out, int size) {
    if (s_starts(in, "Turn complete")) { s_cpy(out, "The turn is ready. Press Done to finish it, or Undo to take a step back", size); return; }
    s_cpy(out, in, size);
    app_plain(out, size);
}

static void describe_shell(const char *text, char *out, int size) {
    s_words w;
    const char *k;
    char rest[120];
    s_split(&w, text);
    k = s_word(&w, 0);
    out[0] = 0;
#define NM(i) (s_eq(s_word(&w, i), "-") ? "a watcher" : tb_name((int)s_num(s_word(&w, i))))
    if (s_eq(k, "JOIN")) s_fmt(out, size, "%s sits down", s_word(&w, 2));
    else if (s_eq(k, "LEAVE")) s_fmt(out, size, "%s stands up", NM(1));
    else if (s_eq(k, "START")) s_cpy(out, "The game starts", size);
    else if (s_eq(k, "END")) {
        const char *how = s_word(&w, 1);
        s_rest(&w, 1, rest, sizeof rest);
        if (s_eq(how, "win")) s_fmt(out, size, "Game over: %s wins", NM(2));
        else if (s_eq(how, "draw")) s_cpy(out, "Game over: a draw", size);
        else if (s_eq(how, "abandoned")) s_cpy(out, "Game over: the table was closed", size);
        else if (s_eq(how, "timeout")) s_fmt(out, size, "Game over: %s ran out of time", NM(2));
        else s_fmt(out, size, "Game over: %s", rest);
    } else if (s_eq(k, "INVITE")) s_fmt(out, size, "%s is invited", s_word(&w, 2));
    else if (s_eq(k, "UNINVITE")) s_fmt(out, size, w.n > 3 ? "%s's invitation ended (%s)" : "%s's invitation ended", s_word(&w, 2), s_word(&w, 3));
    else if (s_eq(k, "GONE")) s_fmt(out, size, "%s is out of the game (%s)", NM(1), s_word(&w, 2));
    else if (s_eq(k, "INTEGRITY") && s_eq(s_word(&w, 1), "false")) {
        int n;
        s_cpy(rest, s_word(&w, 2), sizeof rest);
        n = (int)strlen(rest);
        if (n && rest[n - 1] == '.') rest[n - 1] = 0;
        s_fmt(out, size, "Integrity: %s.", rest);
    }
#undef NM
}

static int is_shell_event(const char *k) {
    static const char *E[] = {"JOIN", "CLIENT", "LEAVE", "START", "END", "CHAT", "INVITE", "UNINVITE", "GONE", "INTEGRITY", 0};
    int i;
    for (i = 0; E[i]; i++) if (s_eq(E[i], k)) return 1;
    return 0;
}

static void remove_pending(const char *name) {
    int i;
    for (i = 0; i < T.npending; i++) if (s_ieq(T.pending[i], name)) { memmove(T.pending[i], T.pending[i + 1], 16 * (T.npending - i - 1)); T.npending--; i--; }
}

/* ---- the turns' programs and machines (the TURN events) --------------------------------------------------------- */
static void annotate(const lst_turn *t) {
    char via[100];
    int i, pick = -1, picked_named = 0;
    lst_via(t->prog, t->mach, via, sizeof via);
    if (!via[0]) return;
    for (i = 0; i < T.nlog; i++) {
        log_line *l = &T.log[i];
        char hay[200], needle[24];
        int named;
        if (!l->move || l->seq <= T.turn_seq || l->seq > t->seq || l->via[0]) continue;
        s_fmt(hay, sizeof hay, " %s ", l->text);
        s_fmt(needle, sizeof needle, " %s ", t->name);
        named = strstr(hay, needle) != 0;
        if (pick < 0 || (named && !picked_named)) { pick = i; picked_named = named; }
    }
    if (pick >= 0) s_cpy(T.log[pick].via, via, sizeof T.log[pick].via);
}
/* a turn record, as the table makes its text: TURN seat name stamp move program machine */
static void take_turn(const s_words *w, long seq) {
    lst_turn t;
    memset(&t, 0, sizeof t);
    t.seq = seq;
    t.seat = (int)s_num(s_word(w, 1));
    s_cpy(t.name, s_word(w, 2), sizeof t.name);
    s_cpy(t.move, s_word(w, 4), sizeof t.move);
    s_cpy(t.prog, s_word(w, 5), sizeof t.prog);
    s_cpy(t.mach, s_word(w, 6), sizeof t.mach);
    annotate(&t);
    T.turn_seq = seq;
}

static void event(const char *text, int quiet, long seq) {
    s_words w;
    const char *k;
    char line[200];
    int joined = T.last_join, jseat = T.last_join_seat;
    s_split(&w, text);
    k = s_word(&w, 0);
    T.last_join = -1;
    if (s_eq(k, "TURN")) { take_turn(&w, seq); return; }
    if (s_eq(k, "CLIENT")) {
        /* what a player plays with: right after their JOIN it finishes that line; later, they came back with
         * another program */
        char via[90];
        int seat = lst_client(text, via, sizeof via);
        if (seat < 0 || seat >= 8) return;
        s_cpy(T.clients[seat], via, sizeof T.clients[seat]);
        if (joined >= 0 && jseat == seat) {
            s_cat(T.log[joined].text, " ", sizeof T.log[joined].text);
            s_cat(T.log[joined].text, via, sizeof T.log[joined].text);
            if (!quiet) pf_say(T.log[joined].text);
        } else {
            s_fmt(line, sizeof line, "%s now plays %s", tb_name(seat), via);
            log_add(line, 0, 0, 0, 0);
            if (!quiet) pf_say(line);
        }
        return;
    }
    if (s_eq(k, "JOIN") && w.n >= 3) {
        int s = (int)s_num(w.w[1]);
        if (s >= 0 && s < 8) { s_cpy(T.names[s], w.w[2], 16); T.clients[s][0] = 0; }
        remove_pending(w.w[2]);
    }
    if (s_eq(k, "LEAVE") && w.n >= 2) { int s = (int)s_num(w.w[1]); if (s >= 0 && s < 8) T.clients[s][0] = 0; }
    if (s_eq(k, "INVITE") && w.n >= 3 && T.npending < 8) { remove_pending(w.w[2]); s_cpy(T.pending[T.npending++], w.w[2], 16); }
    if (s_eq(k, "UNINVITE") && w.n >= 3) remove_pending(w.w[2]);
    if (s_eq(k, "END")) {
        /* the end of the game is announced once the last move has been played back and the board after it is in */
        if (quiet) T.over = 1; else { T.over_pending = 1; T.end_view = T.view_seq; T.won = confetti_wins(text, T.seat); }
    }
    if (T.g && T.g->event) T.g->event(text, quiet);
    if (s_eq(k, "CHAT")) {
        char said[120];
        int seat = s_eq(s_word(&w, 1), "-") ? -1 : (int)s_num(s_word(&w, 1));
        s_cpy(said, s_word(&w, 2), sizeof said);
        log_add(said, 1, seat, seq, 0);
        if (!quiet) {
            int mine = (seat >= 0 && seat == T.seat) || (seat < 0 && T.seat < 0 && T.said > 0);
            if (mine) T.said--;
            else {
                char m[160];
                if (!T.chat_up) T.unread++;
                app_sound(PF_SND_CHAT);
                s_fmt(m, sizeof m, "%s says: %s", seat < 0 ? "A watcher" : tb_name(seat), said);
                pf_say(m);
            }
        }
        return;
    }
    line[0] = 0;
    if (!(T.g && T.g->describe && T.g->describe(text, line, sizeof line))) describe_shell(text, line, sizeof line);
    if (line[0]) {
        log_add(line, 0, 0, seq, !is_shell_event(k));
        if (!quiet) pf_say(line);
        if (s_eq(k, "JOIN")) { T.last_join = T.nlog - 1; T.last_join_seat = (int)s_num(s_word(&w, 1)); }
    }
}

/* the events waiting to be played back (see below) */
#define EQN 96
static struct { char text[240]; long seq; } eq[EQN];
static int eq_n;
static double eq_due;

/* an event of the table, or a turn record: played at once, or when its turn comes */
static void take_event(const char *text, int quiet, long seq) {
    if (!quiet && T.g && T.g->event_ms && eq_n < EQN) {
        s_cpy(eq[eq_n].text, text, sizeof eq[eq_n].text);
        eq[eq_n++].seq = seq;
    } else event(text, quiet, seq);
}

/* ---- the board --------------------------------------------------------------------------------------------- */
static void apply_view_now(int nl, const char **lines, int board) {
    tb_common c;
    int i, mine, waiting;
    char via[90];
    memset(&c, 0, sizeof c);
    c.turn = -1; c.clock_seat = -1;
    for (i = 0; i < 8; i++) T.clients[i][0] = 0;
    for (i = 0; i < nl; i++) {
        s_words w;
        const char *l = lines[i];
        int seat = lst_client(l, via, sizeof via);
        if (seat >= 0) { if (seat < 8) s_cpy(T.clients[seat], via, sizeof T.clients[seat]); continue; }
        s_split(&w, l);
        if (s_eq(s_word(&w, 0), "S")) plain_status(s_word(&w, 1), c.status, sizeof c.status);
        else if (s_eq(s_word(&w, 0), "T") && w.n == 3) { int s = (int)s_num(w.w[1]); if (s >= 0 && s < 8) { c.score[s] = (int)s_num(w.w[2]); c.has_score[s] = 1; } }
        else if (s_eq(s_word(&w, 0), "CLK") && w.n >= 3) { c.clock_seat = (int)s_num(w.w[1]); c.clock_left = (int)s_num(w.w[2]); c.clock_at = pf_now_ms(); }
        else if (s_eq(s_word(&w, 0), "BOT")) { int k; for (k = 1; k < w.n; k++) { int s = (int)s_num(w.w[k]); if (s >= 0 && s < 8) c.bot[s] = 1; } }
        else if (s_eq(s_word(&w, 0), "W")) c.turn = s_eq(s_word(&w, 1), "-") || s_eq(s_word(&w, 1), "-1") ? -1 : (int)s_num(s_word(&w, 1));
    }
    if (strstr(c.status, "Game over") || strstr(c.status, "game over")) {
        if (!T.view_seq || T.over) T.over = 1; else if (!T.over_pending) { T.over_pending = 1; T.end_view = T.view_seq; }
    }
    waiting = !board;
    T.started = !waiting;
    T.c = c;
    T.view_seq++;
    if (T.g && T.g->view) T.g->view(nl, lines);
    mine = tb_my_turn();
    if (mine && !T.was_mine) {
        char m[200], st[160];
        app_sound(PF_SND_TURN);
        st[0] = 0;
        if (T.g && T.g->status) T.g->status(st, sizeof st);
        s_fmt(m, sizeof m, "Your move. %s", st);
        pf_say(m);
    }
    T.was_mine = mine;
}


/* ---- playing the events back --------------------------------------------------------------------------------
 * What happens at a table reaches the program as events, a few at a time. A game that gives its events a duration
 * (event_ms) has them played one after another at their own pace, whoever made them, and a board that arrives while
 * they play waits until they are done, so a turn never jumps to its result. The end of the game is announced after
 * the last of them and after the game has finished animating. A long backlog is played faster by the game, or not at
 * all, so that nobody waits long. */
static int vq_have;
static tb_done_fn pend_fn;          /* a move's callback that waits for the board that came with its reply */
static char pend_final[24];
static char vq_buf[12000];
static const char *vq_lines[400];
static int vq_n;
static int game_busy(void) { return T.g && T.g->animating && T.g->animating(pf_now_ms()); }
static void apply_view(int n, const char **lines) {
    int i, used = 0;
    if (T.g && eq_n && T.view_seq) {
        /* the newest board is kept, and applied once the events have been played */
        vq_n = 0;
        for (i = 0; i < n && i < 400; i++) {
            int len = (int)strlen(lines[i]);
            if (used + len + 1 > (int)sizeof vq_buf) break;
            memcpy(vq_buf + used, lines[i], (size_t)len + 1);
            vq_lines[vq_n++] = vq_buf + used;
            used += len + 1;
        }
        vq_have = 1;
        pf_redraw();
        return;
    }
    vq_have = 0;
    apply_view_now(n, lines, 1);
}
/* played from the frame: the events whose time has come, then the board that waited, then the end of the game */
static void pump(void) {
    double now = pf_now_ms();
    if (!T.open) return;
    while (eq_n && now >= eq_due) {
        char text[240];
        long seq = eq[0].seq;
        s_cpy(text, eq[0].text, sizeof text);
        memmove(&eq[0], &eq[1], sizeof eq[0] * (size_t)(eq_n - 1));
        eq_n--;
        event(text, 0, seq);
        eq_due = now + (T.g && T.g->event_ms ? T.g->event_ms(text, eq_n) : 0);
    }
    if (vq_have && !eq_n) {
        const char *lines[400];
        int i, n = vq_n;
        static char buf[12000];
        memcpy(buf, vq_buf, sizeof buf);
        for (i = 0; i < n; i++) lines[i] = buf + (vq_lines[i] - vq_buf);
        vq_have = 0;
        apply_view_now(n, lines, 1);
        if (pend_fn) { tb_done_fn fn = pend_fn; pend_fn = 0; fn(pend_final); }
    }
    if (T.over_pending && T.view_seq > T.end_view && !eq_n && !vq_have && !game_busy()) {
        T.over_pending = 0; T.over = 1;
        app_sound(PF_SND_END);
        if (T.won && tb_motion()) confetti_start(now);
        T.won = 0;
        pf_redraw();
    }
    if (eq_n || vq_have || T.over_pending) pf_redraw();
}

/* ---- reading a reply of events ----------------------------------------------------------------------------------
 * EVENT table seq kind fields, with a body after some. The events of a reply cover every number after the one
 * asked for, once each and in order, and a run of events the reader does not get is one line, "EVENT table a..b -".
 * A reply with a gap, or a body with fewer lines than it names, lost a line: it is dropped and the table asks
 * again with the same number. The program keeps its own number, the last event it has. */
static int is_event_line(const char *l) { return pn_is(l, "EVENT"); }
/* how many lines follow an event line as its body */
static int body_of(const s_words *w) {
    const char *k = s_word(w, 3);
    if (s_eq(k, "BOARD") || s_eq(k, "RULES")) return (int)s_num(s_word(w, 4));
    if (s_eq(k, "TURN")) return (int)s_num(s_word(w, 7));
    return 0;
}
/* the number an event line starts at, and the number it ends at */
static void span_of(const char *spec, long *a, long *b) {
    const char *dots = strstr(spec, "..");
    *a = s_num(spec);
    *b = dots ? s_num(dots + 2) : *a;
}
static int reply_whole(const pn_reply *r, long *last) {
    int i;
    long expect = 0, a, b;
    for (i = 0; i < r->n; i++) {
        s_words w;
        if (!is_event_line(r->lines[i])) return 0;
        s_split(&w, r->lines[i]);
        if (w.n < 4 || !s_eq(w.w[1], T.tid)) return 0;
        span_of(w.w[2], &a, &b);
        if (expect ? a != expect : a > T.seq + 1) return 0;
        if (b < a) return 0;
        expect = b + 1;
        i += body_of(&w);
        if (i >= r->n) return 0;       /* the body ran past the last line */
    }
    {
        /* OK seq, or OK more seq and OK done seq after a move: the number is the last field */
        char f[24], g[24];
        long seq;
        pn_field(r->final, 1, f, sizeof f);
        if (pn_field(r->final, 2, g, sizeof g)) s_cpy(f, g, sizeof f);
        seq = s_num(f);
        if (expect && expect != seq + 1) return 0;
        *last = seq;
    }
    return 1;
}
/* the events of a reply, new ones only; the board as of its last line is applied; returns the number taken */
static int take_reply(const pn_reply *r, int quiet) {
    int i, taken = 0, nrules = 0;
    long last;
    const char *rules[200];
    if (!pn_ok(r) || !reply_whole(r, &last)) return -1;
    for (i = 0; i < r->n; i++) {
        s_words w;
        long a, b;
        int body, k;
        const char *kind;
        s_split(&w, r->lines[i]);
        span_of(w.w[2], &a, &b);
        kind = s_word(&w, 3);
        body = s_eq(kind, "-") ? 0 : body_of(&w);
        if (b <= T.seq || s_eq(kind, "-")) { i += body; continue; }
        T.seq = b;
        if (s_eq(kind, "RULES")) {
            for (k = 0; k < body && nrules < 200; k++) rules[nrules++] = r->lines[i + 1 + k];
        } else if (s_eq(kind, "BOARD")) {
            if (body > 0) {
                const char *lines[400];
                int n = 0;
                for (k = 0; k < nrules && n < 400; k++) lines[n++] = rules[k];
                for (k = 0; k < body && n < 400; k++) lines[n++] = r->lines[i + 1 + k];
                nrules = 0;
                apply_view(n, lines);
            }
        } else if (s_eq(kind, "TURN")) {
            /* the table's own text: the record's fields, then the body's move, program and machine */
            char text[240], mv[96], pg[64], mc[64];
            mv[0] = pg[0] = mc[0] = 0;
            for (k = 0; k < body; k++) {
                s_words bw;
                s_split(&bw, r->lines[i + 1 + k]);
                if (s_eq(s_word(&bw, 0), "MOVE")) s_cpy(mv, s_word(&bw, 1), sizeof mv);
                else if (s_eq(s_word(&bw, 0), "PROG")) s_cpy(pg, s_word(&bw, 1), sizeof pg);
                else if (s_eq(s_word(&bw, 0), "MACH")) s_cpy(mc, s_word(&bw, 1), sizeof mc);
            }
            s_fmt(text, sizeof text, "TURN\t%s\t%s\t%s\t%s\t%s\t%s", s_word(&w, 4), s_word(&w, 5), s_word(&w, 6), mv, pg, mc);
            take_event(text, quiet, a);
        } else {
            char text[240];
            int o;
            /* the event's own text: its kind and its fields, as they stand after the number */
            o = 0;
            text[0] = 0;
            for (k = 3; k < w.n; k++) {
                if (k > 3) { if (o < (int)sizeof text - 1) text[o++] = '\t'; }
                { const char *p = w.w[k]; while (*p && o < (int)sizeof text - 1) text[o++] = *p++; }
            }
            text[o] = 0;
            if (s_eq(kind, "JOIN") || s_eq(kind, "LEAVE") || s_eq(kind, "START") || s_eq(kind, "END") || s_eq(kind, "INVITE") || s_eq(kind, "UNINVITE") || s_eq(kind, "GONE")) T.tab_changed = 1;
            take_event(text, quiet, a);
        }
        taken++;
        i += body;
    }
    if (nrules && T.g && T.g->view) {
        /* a table still waiting for players: the static data, and no board yet */
        T.c.turn = -1; T.c.clock_seat = -1;
        T.g->view(nrules, rules);
    }
    if (last > T.seq) T.seq = last;
    return taken;
}

/* ---- the table from LIST --------------------------------------------------------------------------------------- */
static void take_tab(const pn_reply *r) {
    static lst_table tabs[LST_TABLES];
    int n = lst_parse_tables(r, tabs, LST_TABLES, 0), i, k;
    T.have_tab = 0;
    for (i = 0; i < n; i++) if (s_eq(tabs[i].id, T.tid)) {
        T.tab = tabs[i]; T.have_tab = 1;
        s_cpy(T.key, tabs[i].key, sizeof T.key);
        app_remember_game(tabs[i].id, tabs[i].key);
        T.seats = tabs[i].seats;
        T.seat = -1;
        for (k = 0; k < tabs[i].seats; k++) {
            s_cpy(T.names[k], tabs[i].seated[k], 16);
            if (s_ieq(tabs[i].seated[k], A.me)) T.seat = k;
        }
    }
}
static void ask_tab(pn_reply_fn fn) {
    char l[40];
    s_fmt(l, sizeof l, "LIST\ttable=%s", T.tid);
    pn_req(l, fn, GEN(T.gen));
}
/* The table as the server has it now. A table that was open when it was first read may have filled and started
 * since, so the screen asks again. */
static void on_tab_poll(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != T.gen) return;
    take_tab(r);
}

/* ---- polling -------------------------------------------------------------------------------------------------- */
static void ask_events(pn_reply_fn fn, long n) {
    char l[80];
    s_fmt(l, sizeof l, "EVENTS\t%s\t%d\tkinds=*\tflags=MC", T.tid, (int)n);
    pn_req(l, fn, GEN(T.gen));
}
/* the number the table holds is after the server's newest event (the server started over): the table opens again */
static void reopen(void) {
    char tid[12];
    s_cpy(tid, T.tid, sizeof tid);
    table_close();
    table_open(tid);
}
static void on_poll(void *ctx, const pn_reply *r) {
    int got;
    if (UNGEN(ctx) != T.gen) return;
    T.busy = 0;
    if (pn_err_is(r->final, "RANGE")) { reopen(); return; }
    got = take_reply(r, 0);
    if (got > 0 && T.tab_changed) { T.tab_changed = 0; ask_tab(on_tab_poll); }
}
static void poll(void) {
    if (T.busy || !T.open || !A.up) return;
    T.busy = 1;
    ask_events(on_poll, T.seq);
}

/* ---- moves -------------------------------------------------------------------------------------------------- */
#define DONES 8
static struct { tb_done_fn fn; int used; } dones[DONES];
static int done_slot(tb_done_fn fn) {
    int k;
    for (k = 0; k < DONES && dones[k].used; k++) {}
    if (k == DONES) k = 0;
    dones[k].used = 1; dones[k].fn = fn;
    return k;
}
/* the final line as a game reads it: OK, OK more, OK done or ERROR */
static void plain_final(const char *final, char *out, int size) {
    char a[24], b[24];
    if (!pn_is(final, "OK")) { s_cpy(out, "ERROR", size); return; }
    pn_field(final, 1, a, sizeof a);
    pn_field(final, 2, b, sizeof b);
    if (s_eq(a, "more") || s_eq(a, "done")) s_fmt(out, size, "OK %s", a);
    else s_cpy(out, "OK", size);
    (void)b;
}
static void on_move(void *ctx, const pn_reply *r) {
    int k = UNGEN(ctx) & 7, gen = UNGEN(ctx) >> 3;
    tb_done_fn fn = dones[k].fn;
    char final[24];
    dones[k].used = 0;
    if (gen != (T.gen & 0xfffffff)) return;
    plain_final(r->final, final, sizeof final);
    if (!pn_ok(r)) {
        char m[160];
        pn_err_text(r->final, m, sizeof m);
        app_plain(m, sizeof m);
        ui_toast(m, 0);
        if (pn_err_is(r->final, "RANGE")) { reopen(); return; }
    } else take_reply(r, 0);
    /* after a move the board has the keys again, never a button that ends the turn */
    if (ui_focused() != T.board_id && !app_modal_open() && !T.chat_up && !T.menu_up) ui_focus(T.board_id);
    /* the callback gets the final line after the board of this reply is in, which may wait for the events to be played */
    if (fn && vq_have) { pend_fn = fn; s_cpy(pend_final, final, sizeof pend_final); }
    else if (fn) fn(final);
    if (T.tab_changed) { T.tab_changed = 0; ask_tab(on_tab_poll); }
    pf_redraw();
}
/* a request that carries a read word, so its reply has the events and the board after it */
static void send_move(const char *verb, const char *tokens, tb_done_fn fn) {
    char l[128], t[100];
    int k = done_slot(fn), i;
    s_cpy(t, tokens ? tokens : "", sizeof t);
    /* each token of a move is a field of its own */
    for (i = 0; t[i]; i++) if (t[i] == ' ') t[i] = '\t';
    s_fmt(l, sizeof l, "%s\t%s\t@%d/*/MC%s%s", verb, T.tid, (int)T.seq, t[0] ? "\t" : "", t);
    pn_req(l, on_move, GEN(((T.gen & 0xfffffff) << 3) | k));
}
void tb_mov(const char *tokens, tb_done_fn fn) { send_move("MOVE", tokens, fn); }
void tb_und(void) { send_move("UNDO", 0, 0); }
void tb_end(void) { send_move("END", 0, 0); }
void tb_chk(const char *tokens, pn_reply_fn fn, void *ctx) {
    char l[128], t[100];
    int i;
    s_cpy(t, tokens, sizeof t);
    for (i = 0; t[i]; i++) if (t[i] == ' ') t[i] = '\t';
    s_fmt(l, sizeof l, "CHECK\t%s\t%s", T.tid, t);
    pn_req(l, fn, ctx);
}

/* ---- opening and closing ----------------------------------------------------------------------------------- */
static void on_first(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != T.gen) return;
    if (!pn_ok(r)) { ui_toast("That table isn't here any more.", 0); return; }
    if (!T.key[0]) s_cpy(T.key, app_game_of_table(T.tid), sizeof T.key);
    T.g = game_for(T.key);
    if (!T.g) { T.soon = 1; return; }       /* a game Play has no board for yet: the table says so */
    if (T.g->open) T.g->open();
    if (take_reply(r, 1) < 0) { ui_toast("That table isn't here any more.", 0); return; }
    {
        char lab[96];
        s_fmt(lab, sizeof lab, "ParlorNet Play. %s, table %s.", app_game_name(T.key), T.tid);
        pf_label(lab);
    }
    T.tab_changed = 0;
    pf_timer(T_POLL, 1000);
    pf_timer(T_CLOCK, 1000);
}
static void on_open_tab(void *ctx, const pn_reply *r) {
    char l[40];
    if (UNGEN(ctx) != T.gen) return;
    take_tab(r);
    if (T.seat < 0) { s_fmt(l, sizeof l, "WATCH\t%s", T.tid); app_send(l); }
    if (T.key[0] && !game_for(T.key)) { T.soon = 1; return; }       /* a game Play has no board for yet: the table says so */
    ask_events(on_first, 0);
}

void table_open(const char *tid) {
    if (A.screen == SC_TABLE && s_eq(T.tid, tid) && T.open) return;
    table_close();
    memset(&T, 0, sizeof T);
    confetti_stop();
    {
        static int gens;
        T.gen = ++gens;
    }
    eq_n = 0; eq_due = 0; vq_have = 0; pend_fn = 0;
    s_cpy(T.tid, tid, sizeof T.tid);
    T.open = 1; T.seat = -1; T.seats = 2; T.last_join = -1; T.c.turn = -1;
    T.say_f.kind = 3;
    T.say_f.max = 60; T.invite_f.max = 12;
    T.board_id = ui_id("board", 0);
    A.screen = SC_TABLE;
    ask_tab(on_open_tab);
    app_ask_chat();                 /* the server may have changed what players may say */
    ui_focus(T.board_id);
    pf_redraw();
}

/* Full screen that the table asked for. A table leaves it when it closes. Full screen that the platform went to by itself, as a
 * program that is full screen all the time does, stays. */
static int table_full;
static void table_fullscreen(int on) {
    table_full = on;
    pf_fullscreen(on);
}

void table_close(void) {
    char l[32];
    if (!T.open) return;
    if (T.g && T.g->close) T.g->close();
    if (T.seat < 0 && A.up) { s_fmt(l, sizeof l, "LEAVE\t%s", T.tid); app_send(l); }
    if (table_full && pf_is_fullscreen()) pf_fullscreen(0);
    table_full = 0;
    T.open = 0; T.g = 0;
    T.gen++;
}
void table_lost(void) { if (T.open) { T.open = 0; T.gen++; if (T.g && T.g->close) T.g->close(); T.g = 0; } }
const char *table_id(void) { return T.tid; }
int tb_events_waiting(void) { return eq_n; }
const char *tb_chat_note(void) { return T.cmd_msg; }
void table_bghome_changed(void) { if (T.g && T.g->palette) T.g->palette(); pf_redraw(); }
void table_palette_changed(void) { if (T.g && T.g->palette) T.g->palette(); pf_redraw(); }

void table_timer(int id) {
    if (!T.open || A.screen != SC_TABLE) return;
    if (id == T_POLL) {
        if (!A.hidden) {
            poll();
            if (T.have_tab && s_eq(T.tab.status, "open")) ask_tab(on_tab_poll);    /* a waiting table fills on its own */
        }
        pf_timer(T_POLL, 1000);
    }
    else if (id == T_CLOCK) { pf_redraw(); pf_timer(T_CLOCK, 1000); }
    else if (id == T_GAME && T.g && T.g->tick) T.g->tick();
}

/* ---- the actions of the table itself ------------------------------------------------------------------------ */
static void resign_answer(int yes) {
    if (!yes || !T.open) return;
    send_move("RESIGN", 0, 0);
}
static void on_left(void *ctx, const pn_reply *r) { (void)ctx; (void)r; app_go("#/lobby"); }
static void stand_up(void) {
    char l[32];
    s_fmt(l, sizeof l, "LEAVE\t%s", T.tid);
    T.seat = -2;                /* no LEAVE again on closing */
    pn_req(l, on_left, 0);
}
static void on_invited(void *ctx, const pn_reply *r) {
    char m[160];
    (void)ctx;
    if (pn_ok(r)) s_fmt(m, sizeof m, strstr(r->final, "offline") ? "The invitation is sent. That player is offline now and gets it after signing in." : "The invitation is sent.");
    else pn_err_text(r->final, m, sizeof m);
    ui_toast(m, pn_ok(r));
    poll();
    if (!pn_ok(r)) ask_tab(on_tab_poll);      /* a refusal such as "the table is not open" means the screen is out of date */
}
static const char *next_bot(void) {
    int i, k;
    for (i = 0; i < 4; i++) {
        int taken = 0;
        for (k = 0; k < 8; k++) if (s_ieq(T.names[k], BOTS[i])) taken = 1;
        for (k = 0; k < T.npending; k++) if (s_ieq(T.pending[k], BOTS[i])) taken = 1;
        if (!taken) return BOTS[i];
    }
    return 0;
}
static void invite(const char *who) {
    char l[64], clean[24];
    pn_clean(who, clean, sizeof clean);
    s_fmt(l, sizeof l, "INVITE\t%s\t%s", T.tid, clean);
    pn_req(l, on_invited, 0);
}
/* a reply to a typed command: its INFO lines are private to this player and show in the chat window, and a DIALOG
 * asks first before something that can't be taken back */
static char dlg_kind[16], dlg_table[16];
static void dlg_answer(int yes) {
    char l[80];
    if (!yes || !dlg_kind[0]) return;
    if (dlg_table[0]) s_fmt(l, sizeof l, "COMMAND\t%s\tYES\t/%s", dlg_table, dlg_kind);
    else s_fmt(l, sizeof l, "COMMAND\tYES\t/%s", dlg_kind);
    pn_req(l, 0, 0);
    poll();
}
static void on_cmd(void *ctx, const pn_reply *r) {
    char text[300], title[40];
    int i, dlg = 0, lines = 0;
    if (UNGEN(ctx) != T.gen) return;
    text[0] = 0;
    for (i = 0; i < r->n; i++) {
        const char *l = r->lines[i];
        if (pn_is(l, "DIALOG")) {
            pn_field(l, 1, dlg_kind, sizeof dlg_kind);
            pn_field(l, 2, dlg_table, sizeof dlg_table);
            dlg = 1;
        } else if (pn_is(l, "INFO")) {
            char t[160];
            pn_field(l, 1, t, sizeof t);
            lines++;
            if (t[0]) { if (text[0]) s_cat(text, " ", sizeof text); s_cat(text, t, sizeof text); }
        }
    }
    if (!pn_ok(r)) { pn_err_text(r->final, text, sizeof text); lines = 1; }
    app_plain(text, sizeof text);
    if (dlg) {
        s_cpy(title, s_eq(dlg_kind, "resign") ? "Resign" : s_eq(dlg_kind, "pass") ? "Pass" : s_eq(dlg_kind, "end") ? "End your turn" : "Are you sure?", sizeof title);
        app_confirm(title, text[0] ? text : "Go on?", "Yes", s_eq(dlg_kind, "resign"), dlg_answer);
        text[0] = 0;
    } else if (pn_ok(r) && (lines > 2 || (int)strlen(text) > 110)) {
        /* a long answer (the terms, the phrases, the ignored players) is read in a window that scrolls, a line to each INFO */
        app_text_open("From the server");
        for (i = 0; i < r->n; i++) {
            const char *l = r->lines[i];
            if (pn_is(l, "INFO")) {
                char one[100];
                pn_field(l, 1, one, sizeof one);
                app_plain(one, sizeof one);
                app_text_add(one);
            }
        }
        text[0] = 0;
    }
    s_cpy(T.cmd_msg, text, sizeof T.cmd_msg);
    if (text[0] && !T.chat_up) ui_toast(text, 1);
    poll();
    pf_redraw();
}
/* a refusal of a chat line (muted, only phrases, chat off) is shown in the chat window */
static void on_said(void *ctx, const pn_reply *r) {
    (void)ctx;
    if (pn_ok(r)) return;
    pn_err_text(r->final, T.cmd_msg, sizeof T.cmd_msg);
    app_plain(T.cmd_msg, sizeof T.cmd_msg);
    if (T.said > 0) T.said--;
    if (!T.chat_up) ui_toast(T.cmd_msg, 0);
    pf_redraw();
}
static void say(void) {
    char clean[64], l[128];
    int n;
    pn_clean(T.say_f.text, clean, sizeof clean);
    n = (int)strlen(clean);
    while (n && clean[n - 1] == ' ') clean[--n] = 0;
    if (!clean[0]) return;
    ui_scroll_stick(ui_id("chat", 3));          /* what the player says comes into view, even from far up the log */
    T.cmd_msg[0] = 0;
    if (clean[0] == '/') {
        /* a line that starts with a slash is a command, as in telnet: the server runs it */
        clean[60] = 0;
        s_fmt(l, sizeof l, "COMMAND\t%s\t%s", T.tid, clean);
        pn_req(l, on_cmd, GEN(T.gen));
        ui_field_set(&T.say_f, "");
        return;
    }
    clean[56] = 0;
    s_fmt(l, sizeof l, "CHAT\t%s\t%s", T.tid, clean);
    T.said++;
    pn_req(l, on_said, 0);
    ui_field_set(&T.say_f, "");
    poll();
}
/* preset mode: a phrase from the server's list is said by its number */
static void say_phrase(int n) {
    char l[48];
    s_fmt(l, sizeof l, "CHAT\t%s\t%d", T.tid, n);
    T.said++;
    ui_scroll_stick(ui_id("chat", 3));
    pn_req(l, on_said, 0);
    T.phr_open = 0;
    poll();
}

/* ---- drawing ----------------------------------------------------------------------------------------------- */
static void board_fn(int kind, float x, float y, int id, int touch, int mods) {
    if (T.g && T.g->pointer) T.g->pointer(kind, x, y, id, touch, mods);
}

/* a player: the color chip, the name, the score and the clock */
static float player_chip(int i, float x, float y, float w, float h, int draw) {
    float s = ui_scale(), cx = x + 8 * s;
    int seated = T.names[i][0] && !s_eq(T.names[i], "-"), turn = T.c.turn == i && !T.over;
    unsigned chip = T.g && T.g->seat_color ? T.g->seat_color(i) : 0;
    char right[24], clk[24];
    float rw = 0;
    if (!draw) return 0;
    gx_fill(x, y, w, h, turn ? 0x3a2f19 : 0x1a1f24, turn ? 1 : 0.9f, 8 * s);
    if (turn) { gx_box b; memset(&b, 0, sizeof b); b.fill = GX_NOFILL; b.line = 1 * s; b.edge = 0x6b5426; b.radius = 8 * s; gx_rect(x, y, w, h, &b); }
    if (chip) { gx_fill(cx, y + h / 2 - 7 * s, 14 * s, 14 * s, chip, 1, 7 * s); gx_fill(cx, y + h / 2 - 7 * s, 14 * s, 14 * s, 0xffffff, 0.12f, 7 * s); cx += 22 * s; }
    right[0] = 0; clk[0] = 0;
    if (T.c.clock_seat == i && !T.over) {
        double left = T.c.clock_left - (pf_now_ms() - T.c.clock_at) / 1000;
        app_secs((long)left, clk, sizeof clk);
    }
    if (T.c.has_score[i]) s_fmt(right, sizeof right, "%d", T.c.score[i]);
    /* a narrow chip puts the clock on a second line, under the name */
    if (clk[0] && w >= 210 * s) rw += gx_measure(clk, 12.5f * s, 400) + 8 * s;
    if (right[0]) rw += gx_measure(right, 15 * s, 700) + 8 * s;
    ui_clip(cx, y, x + w - cx - rw - 4 * s, h);
    if (seated) {
        ui_seg seg[3];
        int n = 0;
        seg[n].text = T.names[i]; seg[n].link = APP_LINK(T.names[i]); seg[n].color = turn ? 0xffffff : UI_INK; seg[n].weight = 700; n++;
        if (i == T.seat) { seg[n].text = " (you)"; seg[n].link = 0; seg[n].color = UI_MUTED; seg[n].weight = 400; n++; }
        else if (T.c.bot[i]) { seg[n].text = " (bot)"; seg[n].link = 0; seg[n].color = UI_MUTED; seg[n].weight = 400; n++; }
        if (w < 210 * s) {
            app_rich(seg, n, cx, y + h / 2 - 15 * s * 0.7f - (clk[0] ? 8 * s : 0), 600 * s, 15 * s, 1);
            if (clk[0]) {
                double left = T.c.clock_left - (pf_now_ms() - T.c.clock_at) / 1000;
                gx_text(clk, cx, y + h / 2 + 12 * s, 12 * s, 400, left < 60 ? UI_DANGER : UI_MUTED, 1, GX_LEFT);
            }
        } else {
            app_rich(seg, n, cx, y + h / 2 - 15 * s * 0.7f - (T.clients[i][0] && h > 50 * s ? 8 * s : 0), 600 * s, 15 * s, 1);
            if (T.clients[i][0] && h > 50 * s) {
                /* a program's name too long for the chip ends in an ellipsis */
                char via[100];
                float room = x + w - cx - rw - 4 * s;
                int n;
                s_cpy(via, T.clients[i], sizeof via);
                n = (int)strlen(via);
                if (gx_measure(via, 11.5f * s, 400) > room) {
                    while (n > 1) {
                        n--;
                        via[n] = 0;
                        s_cat(via, TX_ELLIPSIS, sizeof via);
                        if (gx_measure(via, 11.5f * s, 400) <= room) break;
                        via[n] = 0;
                    }
                }
                gx_text(via, cx, y + h / 2 + 12 * s, 11.5f * s, 400, UI_MUTED, 1, GX_LEFT);
            }
        }
    } else gx_text("(empty seat)", cx, y + h / 2, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
    ui_unclip();
    {
        float rx = x + w - 8 * s;
        if (clk[0] && w >= 210 * s) {
            double left = T.c.clock_left - (pf_now_ms() - T.c.clock_at) / 1000;
            rx -= gx_text(clk, rx, y + h / 2, 12.5f * s, 400, left < 60 ? UI_DANGER : UI_MUTED, 1, GX_RIGHT) + 8 * s;
        }
        if (right[0]) gx_text(right, rx, y + h / 2, 15 * s, 700, UI_INK, 1, GX_RIGHT);
    }
    return h;
}

/* The boxes of the table's own parts, as of the last frame, for the tests of the layout */
#define RECTS 24
static struct { char name[16]; ui_rect r; } rects[RECTS];
static int nrects;
static const char *layout_mode = "";
static float layout_outline[8];     /* where the board is drawn: its four corners, from the top left round to the bottom left */
static void note(const char *name, float x, float y, float w, float h) {
    if (nrects >= RECTS) return;
    s_cpy(rects[nrects].name, name, sizeof rects[nrects].name);
    rects[nrects].r.x = x; rects[nrects].r.y = y; rects[nrects].r.w = w; rects[nrects].r.h = h;
    nrects++;
}
/* the lines "layout mode", "outline" and the board's four corners as x and y, and "name x y w h" for the board, the players, the line about the move and the way back, then the buttons */
int table_layout(char *out, int size) {
    int i, o;
    o = s_fmt(out, size, "layout %s\n", layout_mode);
    o += s_fmt(out + o, size - o, "outline %d %d %d %d %d %d %d %d\n", (int)(layout_outline[0] + 0.5f), (int)(layout_outline[1] + 0.5f), (int)(layout_outline[2] + 0.5f), (int)(layout_outline[3] + 0.5f),
               (int)(layout_outline[4] + 0.5f), (int)(layout_outline[5] + 0.5f), (int)(layout_outline[6] + 0.5f), (int)(layout_outline[7] + 0.5f));
    for (i = 0; i < nrects && o < size - 80; i++)
        o += s_fmt(out + o, size - o, "%s %d %d %d %d\n", rects[i].name, (int)(rects[i].r.x + 0.5f), (int)(rects[i].r.y + 0.5f), (int)(rects[i].r.w + 0.5f), (int)(rects[i].r.h + 0.5f));
    ui_layout(out + o, size - o);
    return (int)strlen(out);
}

/* where the movable things of the board are, for the tests of the pointer (only some games say) */
int table_spots(char *out, int size) {
    out[0] = 0;
    if (T.g == &g_reversi) return rv_spots(out, size);
    if (T.g == &g_gridwords) return gw_spots(out, size);
    if (T.g == &g_rummytile) return rt_spots(out, size);
    if (T.g == &g_backgammon) return bg_spots(out, size);
    return 0;
}

/* the line over the board: whose move it is, or the game's end */
static void turn_line_now(char *out, int size) {
    char hint[96];
    if (T.over) { s_cpy(out, T.c.status[0] ? T.c.status : "Game over", size); return; }
    if (!T.started) { s_cpy(out, "Waiting for players", size); return; }
    if (tb_my_turn()) {
        hint[0] = 0;
        if (T.g && T.g->hint) T.g->hint(hint, sizeof hint);
        s_cpy(out, hint[0] ? hint : "Your move", size);
        return;
    }
    if (T.c.turn >= 0) s_fmt(out, size, "%s to move", tb_name(T.c.turn));
    else s_cpy(out, T.c.status, size);
}
/* while the end of the game waits for the last move to be seen, the line stays as it was */
static void turn_line(char *out, int size) {
    static char last[160];
    if (T.over_pending && last[0]) { s_cpy(out, last, size); return; }
    turn_line_now(out, size);
    s_cpy(last, out, sizeof last);
}

static void pill(float cx, float y, float maxw) {
    float s = ui_scale(), w, size = 15 * s;
    char t[160];
    int mine = tb_my_turn();
    turn_line(t, sizeof t);
    if (!t[0]) return;
    w = gx_measure(t, size, mine ? 700 : 400) + 28 * s;
    if (w > maxw) { size = 13 * s; w = gx_measure(t, size, mine ? 700 : 400) + 28 * s; }
    if (w > maxw) w = maxw;
    if (cx - w / 2 < 6 * s) cx = 6 * s + w / 2;
    if (cx + w / 2 > gx_w() - 6 * s) cx = gx_w() - 6 * s - w / 2;
    gx_fill(cx - w / 2, y, w, 32 * s, mine ? UI_ACCENT : 0x0c0e11, mine ? 0.95f : 0.75f, 16 * s);
    ui_clip(cx - w / 2 + 10 * s, y, w - 20 * s, 32 * s);
    gx_text(t, cx, y + 16 * s, size, mine ? 700 : 400, mine ? UI_ACCENT_INK : 0xf2f2f2, 1, GX_CENTER);
    ui_unclip();
    note("pill", cx - w / 2, y, w, 32 * s);
}

/* how the game's actions are laid out */
#define A_VERT 1        /* in a column; without it, in rows */
#define A_PACK 2        /* in a column: two plain buttons side by side, and a slider's name over its track (a column under 190 points always puts it there) */
#define A_NOLINE 4      /* without the line of words over them */
static int get_actions(g_action *acts, char *line, int size) {
    int n = 0;
    line[0] = 0;
    if (T.g && T.g->actions) n = T.g->actions(acts, line, size);
    return n;
}
/* the line of words over the actions; returns its height, with the space after it */
static float action_line(float x, float y, float w, int draw) {
    g_action acts[GA_ACTIONS];
    char line[200];
    float s = ui_scale();
    get_actions(acts, line, sizeof line);
    return line[0] ? ui_para(line, x, y, w, 14 * s, 400, UI_INK, draw) + 6 * s : 0;
}
static int plain_kind(const g_action *a) { return a->kind != GA_SLIDER && a->kind != GA_PRIMARY && a->kind != GA_SMALL; }
/* the game's actions, laid out in a column (A_VERT) or in rows; returns the height used */
static float actions(float x, float y, float w, int flags, int draw, int *count) {
    float s = ui_scale(), y0 = y, bh = 44 * s, gap = 8 * s, cx = x;
    int vertical = flags & A_VERT, pack = flags & A_PACK;
    g_action acts[GA_ACTIONS];
    char line[200];
    int n, i;
    n = get_actions(acts, line, sizeof line);
    if (count) *count = n;
    if (!(flags & A_NOLINE)) y += action_line(x, y, w, draw);
    for (i = 0; i < n; i++) {
        g_action *a = &acts[i];
        int kind = a->kind == GA_PRIMARY ? UI_PRIMARY : a->kind == GA_DANGER ? UI_DANGER_B : a->kind == GA_ON ? UI_ON : a->kind == GA_SMALL ? UI_SMALL : UI_PLAIN;
        if (a->kind == GA_SLIDER) {
            float lw = 70 * s, sw = vertical ? w : (w > 420 * s ? 360 * s : w);
            char v[48];
            int stacked = vertical && (w < 190 * s || (pack && w < 200 * s));
            if (!vertical && cx > x) { cx = x; y += bh + gap; }
            if (draw) {
                s_fmt(v, sizeof v, "%s %d", a->label, a->value ? *a->value : 0);
                if (stacked) {
                    gx_text(v, x, y + 9 * s, 13.5f * s, 600, UI_INK, 1, GX_LEFT);
                    if (a->value && ui_slider(ui_id("gslide", a->id), x, y + 18 * s, w, 36 * s, a->label, a->value, a->min, a->max) && T.g->act) T.g->act(a->id);
                } else {
                    gx_text(v, x, y + 18 * s, 13.5f * s, 600, UI_INK, 1, GX_LEFT);
                    if (a->value && ui_slider(ui_id("gslide", a->id), x + lw, y, sw - lw, 36 * s, a->label, a->value, a->min, a->max) && T.g->act) T.g->act(a->id);
                }
            }
            y += stacked ? 58 * s : 40 * s;
            continue;
        }
        {
            float bw = vertical ? w : gx_measure(a->label, (a->kind == GA_PRIMARY ? 16 : 15) * s, 700) + 32 * s;
            float h = a->kind == GA_PRIMARY ? 50 * s : a->kind == GA_SMALL ? 30 * s : bh;
            if (!vertical) {
                if (bw < 90 * s) bw = 90 * s;
                if (cx > x && cx + bw > x + w) { cx = x; y += bh + gap; }
                if (draw && ui_button(ui_id("gact", a->id), cx, y, bw, a->kind == GA_SMALL ? 30 * s : bh, a->label, kind, a->enabled) && T.g->act) T.g->act(a->id);
                cx += bw + gap;
            } else if (pack && plain_kind(a) && i + 1 < n && plain_kind(&acts[i + 1]) &&
                       gx_measure(a->label, 15 * s, 700) + 12 * s <= (w - 6 * s) / 2 && gx_measure(acts[i + 1].label, 15 * s, 700) + 12 * s <= (w - 6 * s) / 2) {
                /* two small ones share a row */
                g_action *b = &acts[i + 1];
                float pw = (w - 6 * s) / 2;
                int kind2 = b->kind == GA_DANGER ? UI_DANGER_B : b->kind == GA_ON ? UI_ON : UI_PLAIN;
                if (draw && ui_button(ui_id("gact", a->id), x, y, pw, h, a->label, kind, a->enabled) && T.g->act) T.g->act(a->id);
                if (draw && ui_button(ui_id("gact", b->id), x + pw + 6 * s, y, pw, h, b->label, kind2, b->enabled) && T.g->act) T.g->act(b->id);
                y += h + gap;
                i++;
            } else {
                if (draw && ui_button(ui_id("gact", a->id), x, y, bw, h, a->label, kind, a->enabled) && T.g->act) T.g->act(a->id);
                y += h + gap;
            }
        }
    }
    if (!vertical && n) y += bh + gap;
    return y - y0;
}

/* the card over the board while the table waits for players */
static void waiting_card(ui_rect b) {
    float s = ui_scale(), w = b.w - 32 * s > 420 * s ? 420 * s : b.w - 32 * s, x = b.x + (b.w - w) / 2, y = b.y + b.h * 0.25f, top, iw = w - 36 * s;
    int id = ui_id("card", 40), k;
    char t[300];
    const char *bot = next_bot();
    top = card_begin(id, x, y, w, "Waiting for players", 0);
    t[0] = 0;
    if (!T.tab.pub) s_cat(t, "This table is private. Only invited players can sit down. ", sizeof t);
    if (T.npending) {
        s_cat(t, "Invited: ", sizeof t);
        for (k = 0; k < T.npending; k++) { if (k) s_cat(t, ", ", sizeof t); s_cat(t, T.pending[k], sizeof t); }
        s_cat(t, ".", sizeof t);
    } else s_cat(t, "Invite a player, or the bot.", sizeof t);
    top += ui_para(t, x + 18 * s, top, iw, 14 * s, 400, UI_INK, 1) + 8 * s;
    if (ui_field(ui_id("table", 20), x + 18 * s, top, iw - 100 * s, 42 * s, &T.invite_f, "Name", "Name to invite") ||
        ui_button(ui_id("table", 21), x + 18 * s + iw - 92 * s, top, 92 * s, 42 * s, "Invite", UI_PLAIN, 1)) {
        if (T.invite_f.text[0]) { invite(T.invite_f.text); ui_field_set(&T.invite_f, ""); }
    }
    top += 52 * s;
    if (ui_button(ui_id("table", 22), x + 18 * s, top, iw, 44 * s, "Invite the bot", UI_PRIMARY, bot != 0) && bot) invite(bot);
    top += 44 * s;
    card_end(id, top);
}

/* a line of table talk: names that open profiles, and what it was played with under a move */
static float log_item(const log_line *l, int k, float x, float y, float w, int draw) {
    float s = ui_scale(), h;
    ui_seg seg[24];
    int n = 0;
    if (l->say) {
        static char who[40];
        int known = l->chat_seat >= 0 && T.names[l->chat_seat][0] && !s_eq(T.names[l->chat_seat], "-");
        s_fmt(who, sizeof who, "%s", l->chat_seat < 0 ? "watcher" : tb_name(l->chat_seat));
        seg[n].text = who; seg[n].link = known ? APP_LINK(who) : 0; seg[n].color = UI_ACCENT2; seg[n].weight = 700; n++;
        seg[n].text = ": "; seg[n].link = 0; seg[n].color = UI_ACCENT2; seg[n].weight = 700; n++;
        seg[n].text = l->text; seg[n].link = 0; seg[n].color = 0xffffff; seg[n].weight = 400; n++;
        h = app_rich(seg, n, x, y, w, 14 * s, draw);
    } else {
        /* the seated players' names in it become links */
        static char parts[24][160];
        const char *p = l->text;
        while (*p && n < 22) {
            const char *best = 0;
            int bi = -1, i, blen = 0;
            for (i = 0; i < 8; i++) {
                const char *q;
                int len = (int)strlen(T.names[i]);
                if (!len || s_eq(T.names[i], "-")) continue;
                for (q = p; (q = strstr(q, T.names[i])) != 0; q++) {
                    char b = q == l->text ? ' ' : q[-1], a = q[len];
                    int word = !((b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') || (b >= '0' && b <= '9') || b == '_' || b == '-') &&
                               !((a >= 'a' && a <= 'z') || (a >= 'A' && a <= 'Z') || (a >= '0' && a <= '9') || a == '_' || a == '-');
                    if (word) { if (!best || q < best) { best = q; bi = i; blen = len; } break; }
                }
            }
            if (!best) { s_cpy(parts[n], p, 160); seg[n].text = parts[n]; seg[n].link = 0; seg[n].color = 0xcfd5dc; seg[n].weight = 400; n++; break; }
            if (best > p) { int m = (int)(best - p); memcpy(parts[n], p, (size_t)m); parts[n][m] = 0; seg[n].text = parts[n]; seg[n].link = 0; seg[n].color = 0xcfd5dc; seg[n].weight = 400; n++; }
            s_cpy(parts[n], T.names[bi], 160);
            seg[n].text = parts[n]; seg[n].link = APP_LINK(T.names[bi]); seg[n].color = 0xcfd5dc; seg[n].weight = 400; n++;
            p = best + blen;
        }
        h = app_rich(seg, n, x, y, w, 14 * s, draw);
        if (l->via[0]) h += ui_para(l->via, x + 12 * s, y + h, w - 12 * s, 12 * s, 400, UI_MUTED, draw);
    }
    (void)k;
    return h + 4 * s;
}

static void chat_window(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W < 584 * s ? W - 24 * s : 560 * s, h = H - 48 * s, y, off, listh, content;
    int closed = 0, i;
    ui_rect in;
    if (h > 700 * s) h = 700 * s;
    in = ui_modal_begin(ui_id("chat", 0), w, h, "Table talk", &closed);
    y = in.y + 6 * s;
    listh = in.h - 6 * s - 56 * s;
    {
        /* under the list: what the server said about a command, and the Report button */
        float mh = T.cmd_msg[0] ? ui_para(T.cmd_msg, 0, 0, in.w - 100 * s, 13.5f * s, 400, UI_INK, 0) : 0, rh = (mh > 28 * s ? mh : 28 * s) + 8 * s;
        listh -= rh;
        if (T.cmd_msg[0]) ui_para(T.cmd_msg, in.x, y + listh + 4 * s, in.w - 100 * s, 13.5f * s, 400, UI_INK, 1);
        if (ui_button(ui_id("chat", 9), in.x + in.w - 88 * s, y + listh + 4 * s, 88 * s, 28 * s, "Report", UI_PLAIN, 1)) app_report_open("", T.tid);
        content = 0;
        for (i = 0; i < T.nlog; i++) content += log_item(&T.log[i], i, 0, 0, in.w - 14 * s, 0);
        if (T.log_follow) { T.log_follow = 0; ui_scroll_news(ui_id("chat", 3)); }
        off = ui_scroll_begin_ex(ui_id("chat", 3), in.x, y, in.w, listh, content, UI_SCROLL_FOLLOW);
        {
            float yy = y + off;
            if (!T.nlog) gx_text("Nothing has been said.", in.x, yy + 12 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
            for (i = 0; i < T.nlog; i++) {
                float ih = log_item(&T.log[i], i, 0, 0, in.w - 14 * s, 0);
                if (yy + ih >= y && yy <= y + listh) log_item(&T.log[i], i, in.x, yy, in.w - 14 * s, 1);
                yy += ih;
            }
        }
        ui_scroll_end();
        if (A.chat_mode == APP_CHAT_PRESET) {
            /* only the server's phrases may be said: a button opens a list of them, and a tap on one says it */
            if (ui_button(ui_id("chat", 10), in.x, in.y + in.h - 44 * s, in.w, 44 * s, T.phr_open ? "Close the phrases" : "Say a phrase", UI_PRIMARY, A.nphr > 0)) T.phr_open = !T.phr_open;
            if (T.phr_open && A.nphr) {
                float ph = (A.nphr * 40 * s) < 260 * s ? A.nphr * 40 * s + 8 * s : 268 * s, py = in.y + in.h - 44 * s - 6 * s - ph;
                gx_box pb;
                float po;
                memset(&pb, 0, sizeof pb);
                pb.color = 0x161a1f; pb.radius = 10 * s; pb.line = 1 * s; pb.edge = UI_LINE;
                gx_rect(in.x, py, in.w, ph, &pb);
                po = ui_scroll_begin(ui_id("chat", 11), in.x + 4 * s, py + 4 * s, in.w - 8 * s, ph - 8 * s, A.nphr * 40 * s);
                for (i = 0; i < A.nphr; i++) {
                    char lab[80];
                    float by = py + 4 * s + po + i * 40 * s;
                    s_fmt(lab, sizeof lab, "%d. %s", i + 1, A.phr[i]);
                    if (by + 36 * s >= py && by <= py + ph && ui_button(ui_id("phrase", i), in.x + 4 * s, by, in.w - 20 * s, 36 * s, lab, UI_QUIET, 1)) say_phrase(i + 1);
                }
                ui_scroll_end();
            }
        } else if (ui_field(ui_id("chat", 4), in.x, in.y + in.h - 44 * s, in.w - 90 * s, 44 * s, &T.say_f, "Say something", "Say something") ||
                   ui_button(ui_id("chat", 5), in.x + in.w - 82 * s, in.y + in.h - 44 * s, 82 * s, 44 * s, "Say", UI_PRIMARY, 1)) say();
    }
    ui_modal_end();
    if (closed) { T.chat_up = 0; ui_focus(T.board_id); }
}

static void menu_window(void) {
    float s = ui_scale(), y, bh = 46 * s;
    int closed = 0, n = 0;
    ui_rect in;
    char title[64];
    s_fmt(title, sizeof title, "%s, table %s", app_game_name(T.key), T.tid);
    in = ui_modal_begin(ui_id("tmenu", 0), 420 * s, 380 * s, title, &closed);
    y = in.y;
    if (ui_button(ui_id("tmenu", 1), in.x, y, in.w, bh, "Back to the lobby", UI_PLAIN, 1)) { T.menu_up = 0; app_go("#/lobby"); return; }
    y += bh + 8 * s; n++;
    if (T.seat < 0 || (T.have_tab && s_eq(T.tab.status, "open"))) {
        if (ui_button(ui_id("tmenu", 2), in.x, y, in.w, bh, T.seat < 0 ? "Stop watching" : "Stand up", UI_PLAIN, 1)) {
            T.menu_up = 0;
            if (T.seat < 0) app_go("#/lobby"); else stand_up();
            return;
        }
        y += bh + 8 * s;
    }
    if (pf_has(PF_FULLSCREEN)) {
        if (ui_button(ui_id("tmenu", 3), in.x, y, in.w, bh, pf_is_fullscreen() ? "Leave full screen" : "Full screen", UI_PLAIN, 1)) { T.menu_up = 0; table_fullscreen(!pf_is_fullscreen()); }
        y += bh + 8 * s;
    }
    if (T.seat >= 0 && !T.over && T.started && T.have_tab && s_eq(T.tab.status, "playing")) {
        /* resigning is out of the way, and asks first */
        if (ui_button(ui_id("tmenu", 6), in.x, y, in.w, bh, "Resign", UI_SMALL, 1)) {
            T.menu_up = 0;
            app_confirm("Resign this game?", "Your opponent wins. Leaving the table does not resign, and your seat stays yours.", "Resign", 1, resign_answer);
            return;
        }
        y += bh + 8 * s;
    }
    if (!pf_has(PF_FULLSCREEN)) {
        /* a device that cannot take the page full screen says how it can be played full screen instead */
        char v[8];
        if (pf_param("homescreen", v, sizeof v) >= 0) y += ui_para("To play full screen on this device, add this page to the Home Screen.", in.x, y, in.w, 14 * s, 400, UI_MUTED, 1) + 10 * s;
    }
    if (ui_button(ui_id("tmenu", 4), in.x, y, in.w, bh, "Settings", UI_PLAIN, 1)) { T.menu_up = 0; settings_open(); }
    y += bh + 8 * s;
    if (A.classic[0]) {
        if (ui_button(ui_id("tmenu", 5), in.x, y, in.w, bh, "The table's classic page", UI_PLAIN, 1)) {
            char u[220];
            s_fmt(u, sizeof u, "%stable.htm?t=%s", A.classic, T.tid);
            pf_open_url(u);
        }
        y += bh + 8 * s;
    }
    ui_modal_end();
    if (closed) { T.menu_up = 0; ui_focus(T.board_id); }
    (void)n;
}

/* the tools at the top right: table talk, full screen and the table's menu; returns the left edge they leave */
static float tools(float right, float y) {
    float s = ui_scale(), ib = 44 * s, tx = right - ib;
    if (ui_icon_button(ui_id("table", 2), tx, y, ib, GX_I_MENU, "The table's menu", 0)) T.menu_up = 1;
    tx -= ib + 6 * s;
    if (pf_has(PF_FULLSCREEN)) {
        if (ui_icon_button(ui_id("table", 3), tx, y, ib, pf_is_fullscreen() ? GX_I_UNFULL : GX_I_FULL, pf_is_fullscreen() ? "Leave full screen" : "Full screen", 0))
            table_fullscreen(!pf_is_fullscreen());
        tx -= ib + 6 * s;
    }
    if (A.chat_mode != APP_CHAT_OFF) {
        if (ui_icon_button(ui_id("table", 4), tx, y, ib, GX_I_CHAT, T.unread ? "Table talk, new messages" : "Table talk", T.unread)) {
            T.chat_up = 1; T.unread = 0; T.phr_open = 0; ui_focus(0);
        }
    }
    return tx - 8 * s;
}
/* the way back and the table's name; returns its right edge */
static float title(float x, float y, float maxw) {
    float s = ui_scale(), ib = 44 * s, size = 16 * s, room = maxw - ib - 8 * s;
    char lab[48];
    if (ui_icon_button(ui_id("table", 1), x, y, ib, GX_I_BACK, "Back to the lobby", 0)) app_go("#/lobby");
    /* a long name takes a smaller size where the room is short */
    if (gx_measure(app_game_name(T.key), size, 600 | TX_SERIF) > room - 2 * s) size = 14 * s;
    ui_clip(x + ib + 8 * s, y, room, ib);
    gx_text(app_game_name(T.key), x + ib + 10 * s, y + 14 * s, size, 600 | TX_SERIF, UI_HEAD, 1, GX_LEFT);
    s_fmt(lab, sizeof lab, "Table %s", T.tid);
    gx_text(lab, x + ib + 10 * s, y + 33 * s, 12.5f * s, 400, UI_MUTED, 1, GX_LEFT);
    ui_unclip();
    return x + ib + 10 * s + gx_measure(app_game_name(T.key), size, 600 | TX_SERIF) + 16 * s;
}

static ui_rect ui_rect_of(float x, float y, float w, float h) { ui_rect r; r.x = x; r.y = y; r.w = w; r.h = h; return r; }
typedef struct { int strips, sides, aflags, cols; float cw, rw, top, bottom, chip_h, chips; ui_rect board; } layout_t;
static float fit(ui_rect r, float aw, float ah) {
    float a = r.w / aw, b = r.h / ah;
    return a < b ? a : b;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float chips_h(int n, float w, int draw_gap) {
    float s = ui_scale(), h = 0;
    int i;
    for (i = 0; i < n; i++) h += (w < 210 * s ? 52 : T.clients[i][0] ? 58 : 40) * s + (draw_gap ? 6 * s : 0);
    return h;
}
/* How far a box reaches into the board's outline, in points. The outline is the board's four corners as gx_outline gives
 * them. A box at the left reaches in from the outline's left edge, and one at the right from its right edge. */
static float intrusion(const float *o, float W, float x0, float y0, float x1, float y1) {
    int left = x0 + x1 < W;
    float ya = y0 > o[1] ? y0 : o[1], yb = y1 < o[7] ? y1 : o[7], a, b;
    if (ya >= yb) return 0;
    if (left) {
        a = x1 - (o[0] + (o[6] - o[0]) * (ya - o[1]) / (o[7] - o[1]));
        b = x1 - (o[0] + (o[6] - o[0]) * (yb - o[1]) / (o[7] - o[1]));
    } else {
        a = (o[2] + (o[4] - o[2]) * (ya - o[3]) / (o[5] - o[3])) - x0;
        b = (o[2] + (o[4] - o[2]) * (yb - o[3]) / (o[5] - o[3])) - x0;
    }
    return a > b ? a : b;
}

/* the columns: the way back and the players at the left, the tools and the actions at the right, the board between.
 * L.sides is 0 when no columns fit */
static layout_t sides_layout(float W, float H, int n) {
    float s = ui_scale(), m = 6 * s;
    float tw = 44 * s + 10 * s + gx_measure(app_game_name(T.key), 14 * s, 600 | TX_SERIF) + 6 * s;      /* the way back and the name, at its smaller size */
    int pass;
    layout_t L;
    memset(&L, 0, sizeof L);
    /* the board must have a fair part of the width, and where nothing does it takes less before the strips are tried.
     * Packed actions try wider columns, one after another, until they are short enough. */
    for (pass = 0; pass < 4; pass++) {
        int pk = pass & 1, fl = A_VERT | (pk ? A_PACK | A_NOLINE : 0), k;
        float cw = clampf(W * 0.2f, 150 * s, 210 * s), least = pass < 2 ? 0.35f : 0.25f;
        if (cw < tw) cw = tw < 210 * s ? tw : 210 * s;
        for (k = 0; k < (pk ? 5 : 1); k++) {
            float rw = pk ? (176 + 21 * k) * s : clampf(W * 0.22f, 156 * s, 230 * s);
            float lh = m + 44 * s + 14 * s + chips_h(n, cw, 1) + (pk ? action_line(0, 0, cw, 0) : 0);
            float rh = m + 44 * s + 10 * s + actions(0, 0, rw, fl, 0, 0);
            if (lh <= H - m && rh <= H - m && W - 4 * m - cw - rw >= W * least) {
                L.sides = 1; L.cw = cw; L.rw = rw; L.aflags = fl;
                L.board = ui_rect_of(2 * m + cw, m, W - 4 * m - cw - rw, H - 2 * m);
                return L;
            }
        }
    }
    return L;
}

/* one strip across the top and one under the board */
static layout_t strips_layout(float W, float H, int n) {
    float s = ui_scale(), m = 6 * s, pad = 10 * s, avail = W - 2 * m;
    layout_t L;
    memset(&L, 0, sizeof L);
    L.strips = 1;
    L.cols = (int)(avail / (170 * s));
    if (L.cols < 1) L.cols = 1;
    if (L.cols > n) L.cols = n;
    if (L.cols > 2 && W < 600 * s) L.cols = 2;
    L.chip_h = (avail - (L.cols - 1) * 6 * s) / L.cols < 210 * s ? 50 * s : 40 * s;
    L.chips = ((n + L.cols - 1) / L.cols) * (L.chip_h + 6 * s);
    L.top = m + 44 * s + 6 * s + L.chips;
    L.bottom = actions(0, 0, W - 2 * pad, 0, 0, 0) + m;
    L.board = ui_rect_of(m, L.top, W - 2 * m, H - L.top - L.bottom);
    return L;
}

/* whether the boxes of the corners stay out of where a board is drawn, for the board's rectangle (before the line over a
 * board's top edge takes its room) */
static int corners_clear(float W, float H, const gx_view *v, int top_room, ui_rect b, float cw, float rw, float lh, float rh) {
    float s = ui_scale(), m = 6 * s, ib = 44 * s, o[8], ty = top_room ? 38 * s : 0;
    float tl = gx_measure(app_game_name(T.key), 17 * s, 600 | TX_SERIF) + ib + 26 * s;     /* the way back and the name */
    (void)H;
    gx_outline(v, b.x, b.y + ty, b.w, b.h - ty, 0.3f, o);
    tl = tl < cw + 70 * s ? tl : cw + 70 * s;
    return intrusion(o, W, m, m, m + tl, m + ib) <= 16 * s
        && intrusion(o, W, m, m + ib + 14 * s, m + cw, lh) <= 16 * s
        && intrusion(o, W, W - m - 3 * (ib + 6 * s), m, W - m, m + ib) <= 16 * s
        && intrusion(o, W, W - m - rw, m + ib + 10 * s, W - m, rh) <= 16 * s;
}

/* The layout is one of three. With corners, on a wide screen, the board has the canvas and the way back, the players,
 * the tools and the actions lie over its corners, where the board's drawing leaves them empty. The camera's view of the
 * board says where it is drawn (gx_outline). A board that the boxes would cover is drawn smaller, down to four fifths of
 * the width and height, centered and low, until they clear it. With sides,
 * on a wide screen where the corners will not do or for a board that fills its room, the way back and the players are
 * in a column at the left, the tools and the actions are in a column at the right, and the board is between them. When
 * the actions are too tall for their column they pack two to a row, and the words over them move to the left column.
 * With strips, on a tall screen or where nothing else fits, one strip across the top holds the way back, the tools and
 * the players, and one under the board holds the actions. A board that fills its room takes all the height between the
 * strips. On a wide screen the layout that leaves the board largest wins, the corners first and then the columns. */
static layout_t choose(float W, float H, const gx_view *v, int top_room, float aw, float ah, int n, int fill) {
    float s = ui_scale(), m = 6 * s, ty = top_room ? 38 * s : 0, fc = 0, fs = 0, fr = 0;
    layout_t L, C, S, R;
    memset(&L, 0, sizeof L);
    memset(&C, 0, sizeof C);
    memset(&S, 0, sizeof S);
    if (W >= H * 1.15f) {
        if (!fill) {
            ui_rect full = ui_rect_of(m, m, W - 2 * m, H - 2 * m);
            float f = fit(full, aw, ah), sx = (W - aw * f) / 2, lh, rh;
            float cw = clampf(sx - 4 * s, 150 * s, 210 * s), rw = clampf(sx - 4 * s, 156 * s, 230 * s);
            lh = m + 44 * s + 14 * s + chips_h(n, cw, 1);
            rh = m + 44 * s + 10 * s + actions(0, 0, rw, A_VERT, 0, 0);
            if (lh <= H - m && rh <= H - m) {
                int k;
                for (k = 100; k >= 80; k -= 2) {
                    ui_rect b = ui_rect_of(0, 0, full.w * k / 100, full.h * k / 100);
                    b.x = (W - b.w) / 2; b.y = H - m - b.h;
                    if (corners_clear(W, H, v, top_room, b, cw, rw, lh, rh)) {
                        C.cw = cw; C.rw = rw; C.board = b;
                        fc = fit(ui_rect_of(b.x, b.y + ty, b.w, b.h - ty), aw, ah);
                        if (k == 100) return C;
                        break;
                    }
                }
            }
        }
        S = sides_layout(W, H, n);
        if (S.sides) fs = fit(ui_rect_of(S.board.x, S.board.y + ty, S.board.w, S.board.h - ty), aw, ah);
        if (fc > 0 && !fill) {
            R = strips_layout(W, H, n);
            fr = fit(ui_rect_of(R.board.x, R.board.y + ty, R.board.w, R.board.h - ty), aw, ah);
            if (fc >= fs && fc >= fr) return C;
        }
        if (S.sides && fill) return S;
        if (S.sides) {
            R = strips_layout(W, H, n);
            fr = fit(ui_rect_of(R.board.x, R.board.y + ty, R.board.w, R.board.h - ty), aw, ah);
            return fr <= fs ? S : R;
        }
    }
    return strips_layout(W, H, n);
}

/* the table of a game Play has no board for yet */
static void soon_draw(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W - 32 * s > 480 * s ? 480 * s : W - 32 * s, x = (W - w) / 2, y = H * 0.22f, top;
    int id = ui_id("card", 41);
    char t[64];
    title(10 * s, 10 * s, W - 20 * s);
    s_fmt(t, sizeof t, "%s is not in Play", app_game_name(T.key));
    top = card_begin(id, x, y, w, t, 0);
    top += ui_para(APP_NOT_HERE, x + 18 * s, top, w - 36 * s, 15 * s, 400, UI_INK, 1) + 12 * s;
    if (ui_button(ui_id("soon", 10), x + 18 * s, top, 180 * s, 44 * s, "Back to the lobby", UI_PRIMARY, 1)) app_go("#/lobby");
    if (A.classic[0] && ui_button(ui_id("soon", 11), x + 206 * s, top, 160 * s, 44 * s, "The ways to play", UI_PLAIN, 1)) {
        char u[200];
        s_fmt(u, sizeof u, "%swelcome.htm", A.classic);
        pf_open_url(u);
    }
    top += 44 * s;
    card_end(id, top);
}

void table_draw(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), m = 6 * s, ib = 44 * s, aw, ah, px, py, chips_y = -1;
    int i, n = T.seats < 1 ? 2 : T.seats;
    g_scene sc;
    ui_rect b;
    layout_t L;
    char lab[400], st[320];
    if (T.soon) { soon_draw(); return; }
    pump();
    memset(&sc, 0, sizeof sc);
    sc.items = items; sc.max = ITEMS; sc.bg = 0x121519;
    sc.view.w = 8; sc.view.h = 8; sc.view.tilt = 0; sc.view.pad = 0.2f;
    if (T.g && T.g->frame) T.g->frame(pf_now_ms(), &sc);
    aw = sc.view.w + 2 * (sc.view.pad ? sc.view.pad : 0.4f);
    ah = sc.view.h + 2 * (sc.view.pad ? sc.view.pad : 0.4f);
    if (n > 8) n = 8;
    nrects = 0;
    L = choose(W, H, &sc.view, sc.top_room, aw, ah, n, sc.fill);
    layout_mode = L.strips ? "strips" : L.sides ? "sides" : "corners";
    b = L.board;
    if (L.strips) {
        /* the board takes the height it needs, the actions come right under it, and the two sit in the middle of the room */
        float need = fit(b, aw, ah) * ah, room = H - (L.top - L.chips) - m, acts = L.bottom - m, start;
        if (!sc.fill && b.h > need) {
            b.h = need;
            start = (L.top - L.chips) + (room - L.chips - need - acts) / 2;
            if (start < L.top - L.chips) start = L.top - L.chips;
            b.y = start + L.chips;
            chips_y = start;
        }
    }
    if (sc.top_room) { b.y += 38 * s; b.h -= 38 * s; }     /* the line about the move has its own room above this board */
    T.board = b;
    note("board", b.x, b.y, b.w, b.h);
    if (sc.fill) {
        layout_outline[0] = b.x; layout_outline[1] = b.y; layout_outline[2] = b.x + b.w; layout_outline[3] = b.y;
        layout_outline[4] = b.x + b.w; layout_outline[5] = b.y + b.h; layout_outline[6] = b.x; layout_outline[7] = b.y + b.h;
    } else if (b.w > 10 && b.h > 10) gx_outline(&sc.view, b.x, b.y, b.w, b.h, 0.3f, layout_outline);
    /* the board first, so that what lies over it takes the pointer before it */
    if (T.g && b.w > 10 && b.h > 10) {
        gx_scene(b.x, b.y, b.w, b.h, &sc.view, sc.items, sc.n, sc.bg);
        ui_board(T.board_id, b.x, b.y, b.w, b.h, board_fn);
        st[0] = 0;
        if (T.g->status) T.g->status(st, sizeof st);
        s_fmt(lab, sizeof lab, "%s board. %s %s", app_game_name(T.key), T.c.status, st);
        ui_board_label(T.board_id, lab);
        /* the board has the keys whenever nothing else does */
        if (!ui_focused() && !ui_typing() && !app_modal_open() && !T.chat_up && !T.menu_up) ui_focus_quiet(T.board_id);
        gx_project(sc.view.w / 2, 0, 0, &px, &py);
    } else {
        px = b.x + b.w / 2; py = b.y;
        if (!T.g) gx_text("Opening the table" TX_ELLIPSIS, b.x + b.w / 2, b.y + b.h / 2, 16 * s, 400, UI_MUTED, 1, GX_CENTER);
    }
    if (!L.strips) {
        float y = m, left, right;
        right = title(m, y, L.sides ? L.cw : L.cw + 70 * s);
        note("title", m, y, right - m - 16 * s < (L.sides ? L.cw : L.cw + 70 * s) ? right - m - 16 * s : (L.sides ? L.cw : L.cw + 70 * s), ib);
        y += ib + 14 * s;
        for (i = 0; i < n; i++) {
            float ch = (L.cw < 210 * s ? 52 : T.clients[i][0] ? 58 : 40) * s;
            note("chip", m, y, L.cw, ch);
            y += player_chip(i, m, y, L.cw, ch, 1) + 6 * s;
        }
        if (L.sides && (L.aflags & A_NOLINE)) {
            float lh = action_line(m, y + 4 * s, L.cw, 1);
            if (lh > 0) note("line", m, y + 4 * s, L.cw, lh - 6 * s);
        }
        left = tools(W - m, m);
        note("tools", left + 8 * s, m, W - m - left - 8 * s, ib);
        actions(W - m - L.rw, m + ib + 10 * s, L.rw, L.sides ? L.aflags : A_VERT, 1, 0);
    } else {
        float pw = ((W - 2 * m) - (L.cols - 1) * 6 * s) / L.cols, y = chips_y >= 0 ? chips_y : m + ib + 6 * s, left, right;
        right = title(m, m, W - 2 * m - 3 * (ib + 6 * s));
        note("title", m, m, right - m - 16 * s < W - 2 * m - 3 * (ib + 6 * s) ? right - m - 16 * s : W - 2 * m - 3 * (ib + 6 * s), ib);
        left = tools(W - m, m);
        note("tools", left + 8 * s, m, W - m - left - 8 * s, ib);
        for (i = 0; i < n; i++) {
            float cx = m + (i % L.cols) * (pw + 6 * s), cy = y + (i / L.cols) * (L.chip_h + 6 * s);
            note("chip", cx, cy, pw, L.chip_h);
            player_chip(i, cx, cy, pw, L.chip_h, 1);
        }
        actions(10 * s, b.y + b.h + 4 * s, W - 20 * s, 0, 1, 0);
    }
    /* the line about the move, at the board's top edge, with little between */
    if (T.g) {
        float py2 = sc.top_room ? b.y - 36 * s : py - 36 * s;
        if (py2 < (L.strips && !sc.top_room ? b.y : m)) py2 = L.strips && !sc.top_room ? b.y : m;
        pill(L.sides ? b.x + b.w / 2 : px, py2, L.sides ? b.w : L.strips ? W - 2 * m : W - 2 * (3 * ib + 12 * s + 14 * s));
        if (T.g->overlay) T.g->overlay(b.x, b.y, b.w, b.h);
        confetti_draw(pf_now_ms());
        if (T.g->animating && T.g->animating(pf_now_ms())) pf_redraw();
    }
    if (T.have_tab && s_eq(T.tab.status, "open") && T.tab.filled < T.tab.seats && T.seat >= 0 && !T.started) waiting_card(b);
    if (T.chat_up) chat_window();
    if (T.menu_up) menu_window();
}

int table_key(int key, int mods, int intext) {
    (void)intext;
    if (T.chat_up || T.menu_up) return 0;
    if (ui_focused() == T.board_id || !ui_focused()) {
        if (T.g && T.g->keydown && T.g->keydown(key, mods)) { pf_redraw(); return 1; }
        if ((key == 'f' || key == 'F') && !(mods & (PN_CTRL | PN_CMD | PN_ALT)) && pf_has(PF_FULLSCREEN)) { table_fullscreen(!pf_is_fullscreen()); return 1; }
        if (key == PN_K_ESC && pf_is_fullscreen()) { table_fullscreen(0); return 1; }
    }
    return 0;
}
void table_pointer_any(void) {}
void table_input(void) { if (T.open && T.g && T.g->input) T.g->input(); }
int table_wheel(float x, float y, float dx, float dy, int mods) {
    ui_rect b = T.board;
    if (!T.g || !T.g->wheel || T.chat_up || T.menu_up || app_modal_open()) return 0;
    if (x < b.x || y < b.y || x >= b.x + b.w || y >= b.y + b.h) return 0;
    if (T.g->wheel(x, y, dx, dy, mods)) { pf_redraw(); return 1; }
    return 0;
}
