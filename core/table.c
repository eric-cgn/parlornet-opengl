/* ParlorNet Play's core: a table. The board takes the screen but a small margin, and everything else lies over its
 * corners: the players with their scores and clocks, a line saying whose move it is at the board's top edge, and
 * the game's actions. On a wide screen they are in the top left and top right corners, where the perspective leaves
 * the screen empty, and on a tall screen they are in slim strips over the board's top and bottom edges, so the
 * layout follows a phone as it turns. Table talk and the notes are in a window that opens from the chat button, which
 * counts the messages that came while it was closed. Leaving a
 * table never resigns: the seat waits and the turn clock runs. Resign is in the table's menu and asks first.
 *
 * The table asks for new events (SIN) every second while it shows, and for the view (VUE) when something happened.
 * A move's reply carries its events at once. The table's turns (TRN) say which program and machine each turn was
 * played with, and those go under the move's line in the table talk. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"
#include "lists.h"
#include "game.h"

static const char *BOTS[4] = {"bot", "bot1", "bot2", "bot3"};

#define LOG_MAX 200
typedef struct {
    char text[160], via[100];
    int say, chat_seat, move;
    long seq;
} log_line;

#define NOTES 40
#define ITEMS 4000

static struct {
    char tid[12], key[24];
    int gen, open, seat, seats, over, geo, started, busy, need_view, was_mine, closed, soon;
    int over_pending, end_view, view_seq;     /* the end of the game waits for the last move to be seen */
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
    struct { char when[24], who[16], text[64]; } notes[NOTES];
    int nnotes, notes_loaded;
    long turn_seq;
    int no_turns, turns_busy;
    double turns_at;
    /* windows */
    int chat_up, chat_tab, menu_up;
    ui_field_t say_f, note_f, invite_f;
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
    if (s_starts(in, "Turn complete")) { s_cpy(out, "The turn is ready: Done to finish it, or Undo to take a step back", size); return; }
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
    else if (s_eq(k, "INT") && s_eq(s_word(&w, 1), "false")) {
        int n;
        s_rest(&w, 2, rest, sizeof rest);
        n = (int)strlen(rest);
        if (n && rest[n - 1] == '.') rest[n - 1] = 0;
        s_fmt(out, size, "Integrity: %s.", rest);
    }
#undef NM
}

static int is_shell_event(const char *k) {
    static const char *E[] = {"JOIN", "CLIENT", "LEAVE", "START", "END", "CHT", "INVITE", "UNINVITE", "GONE", "TURN", "INT", 0};
    int i;
    for (i = 0; E[i]; i++) if (s_eq(E[i], k)) return 1;
    return 0;
}

static void remove_pending(const char *name) {
    int i;
    for (i = 0; i < T.npending; i++) if (s_ieq(T.pending[i], name)) { memmove(T.pending[i], T.pending[i + 1], 16 * (T.npending - i - 1)); T.npending--; i--; }
}

static void event(const char *text, int quiet, long seq) {
    s_words w;
    const char *k;
    char line[200];
    int joined = T.last_join, jseat = T.last_join_seat;
    s_split(&w, text);
    k = s_word(&w, 0);
    T.last_join = -1;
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
        /* the end of the game is announced once the last move has been played back and the view after it is in */
        if (quiet) T.over = 1; else { T.over_pending = 1; T.end_view = T.view_seq; }
    }
    if (T.g && T.g->event) T.g->event(text, quiet);
    if (s_eq(k, "CHT")) {
        char said[120];
        int seat = s_eq(s_word(&w, 1), "-") ? -1 : (int)s_num(s_word(&w, 1));
        s_rest(&w, 2, said, sizeof said);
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
static struct { char text[160]; long seq; } eq[EQN];
static int eq_n;
static double eq_due;

/* EVT lines of this table, new ones only; returns how many */
static int take_events(const pn_reply *r, int quiet) {
    int i, any = 0;
    for (i = 0; i < r->n; i++) {
        s_words w;
        long seq;
        char rest[160];
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "EVT") || !s_eq(s_word(&w, 1), T.tid)) continue;
        seq = s_num(s_word(&w, 2));
        if (seq <= T.seq) continue;
        T.seq = seq;
        any++;
        s_rest(&w, 3, rest, sizeof rest);
        if (!quiet && T.g && T.g->event_ms && eq_n < EQN) {
            s_cpy(eq[eq_n].text, rest, sizeof eq[eq_n].text);
            eq[eq_n++].seq = seq;
        } else event(rest, quiet, seq);
    }
    return any;
}

/* ---- the turns' programs and machines (TRN) -------------------------------------------------------------------- */
static void ask_turns(void);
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
static void on_turns(void *ctx, const pn_reply *r) {
    static lst_turn turns[60];
    int n, i, first;
    if (UNGEN(ctx) != T.gen) return;
    T.turns_busy = 0;
    if (!pn_ok(r)) { T.no_turns = 1; return; }
    n = lst_parse_turns(r, turns, 60);
    first = !T.turn_seq;
    for (i = 0; i < n; i++) {
        if (turns[i].seq > T.seq) break;            /* its events are not here yet: next time */
        /* the first of a cut list (the latest 50) has no known start: it only marks where the next begins */
        if (!(first && i == 0 && n >= 50)) annotate(&turns[i]);
        T.turn_seq = turns[i].seq;
    }
}
static void ask_turns(void) {
    char line[40];
    double wait = T.turns_at + 3000 - pf_now_ms();
    if (T.no_turns || !T.open) return;
    if (T.turns_busy || wait > 0) { pf_timer(T_TURNS, wait > 500 ? (int)wait : 500); return; }
    T.turns_at = pf_now_ms(); T.turns_busy = 1;
    s_fmt(line, sizeof line, "TRN %s %d", T.tid, (int)T.turn_seq);
    pn_req(line, on_turns, GEN(T.gen));
}

/* ---- notes (NOTE) ---------------------------------------------------------------------------------------------- */
static void on_notes(void *ctx, const pn_reply *r) {
    int i;
    if (UNGEN(ctx) != T.gen || !pn_ok(r)) return;
    T.nnotes = 0; T.notes_loaded = 1;
    for (i = 0; i < r->n && T.nnotes < NOTES; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "NOTE") || w.n < 4) continue;
        s_cpy(T.notes[T.nnotes].when, w.w[1], 24);
        s_cpy(T.notes[T.nnotes].who, s_eq(w.w[2], "-") ? "" : w.w[2], 16);
        s_rest(&w, 3, T.notes[T.nnotes].text, 64);
        T.nnotes++;
    }
}
static void ask_notes(void) { char l[24]; s_fmt(l, sizeof l, "NOTE %s", T.tid); pn_req(l, on_notes, GEN(T.gen)); }

/* ---- the view ---------------------------------------------------------------------------------------------- */
static void apply_view_now(int nl, const char **lines) {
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
        if (s_eq(s_word(&w, 0), "S")) plain_status(l + 2, c.status, sizeof c.status);
        else if (s_eq(s_word(&w, 0), "T") && w.n == 3) { int s = (int)s_num(w.w[1]); if (s >= 0 && s < 8) { c.score[s] = (int)s_num(w.w[2]); c.has_score[s] = 1; } }
        else if (s_eq(s_word(&w, 0), "CLK") && w.n >= 3) { c.clock_seat = (int)s_num(w.w[1]); c.clock_left = (int)s_num(w.w[2]); c.clock_at = pf_now_ms(); }
        else if (s_eq(s_word(&w, 0), "BOT")) { int k; for (k = 1; k < w.n; k++) { int s = (int)s_num(w.w[k]); if (s >= 0 && s < 8) c.bot[s] = 1; } }
        else if (s_eq(s_word(&w, 0), "W")) c.turn = s_eq(s_word(&w, 1), "-") || s_eq(s_word(&w, 1), "-1") ? -1 : (int)s_num(s_word(&w, 1));
    }
    if (strstr(c.status, "Game over") || strstr(c.status, "game over")) {
        if (!T.view_seq || T.over) T.over = 1; else if (!T.over_pending) { T.over_pending = 1; T.end_view = T.view_seq; }
    }
    waiting = strstr(c.status, "Waiting for players") != 0;
    if (nl > 3 && !waiting) T.geo = 1;
    T.started = !waiting && !(T.have_tab && s_eq(T.tab.status, "open"));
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
 * (event_ms) has them played one after another at their own pace, whoever made them, and a view that arrives while
 * they play waits until they are done, so a turn never jumps to its result. The end of the game is announced after
 * the last of them and after the game has finished animating. A long backlog is played faster by the game, or not at
 * all, so that nobody waits long. */
static int vq_have;
static char vq_buf[12000];
static const char *vq_lines[400];
static int vq_n;
static int game_busy(void) { return T.g && T.g->animating && T.g->animating(pf_now_ms()); }
static void apply_view(const pn_reply *r) {
    int i, used = 0;
    if (T.g && eq_n && T.view_seq) {
        /* the newest view is kept, and applied once the events have been played */
        vq_n = 0;
        for (i = 0; i < r->n && i < 400; i++) {
            int len = (int)strlen(r->lines[i]);
            if (used + len + 1 > (int)sizeof vq_buf) break;
            memcpy(vq_buf + used, r->lines[i], (size_t)len + 1);
            vq_lines[vq_n++] = vq_buf + used;
            used += len + 1;
        }
        vq_have = 1;
        pf_redraw();
        return;
    }
    vq_have = 0;
    apply_view_now(r->n, r->lines);
}
/* played from the frame: the events whose time has come, then the view that waited, then the end of the game */
static void pump(void) {
    double now = pf_now_ms();
    if (!T.open) return;
    while (eq_n && now >= eq_due) {
        char text[160];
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
        apply_view_now(n, lines);
    }
    if (T.over_pending && T.view_seq > T.end_view && !eq_n && !vq_have && !game_busy()) {
        T.over_pending = 0; T.over = 1;
        app_sound(PF_SND_END);
        pf_redraw();
    }
    if (eq_n || vq_have || T.over_pending) pf_redraw();
}

static void on_view(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != T.gen || !pn_ok(r)) return;
    apply_view(r);
}
static void ask_view(pn_reply_fn fn) {
    char l[32];
    s_fmt(l, sizeof l, "VUE %s %s", T.tid, T.geo ? "MTC" : "GMTC");
    pn_req(l, fn ? fn : on_view, GEN(T.gen));
}

/* ---- the table from LST ---------------------------------------------------------------------------------------- */
static void take_tab(const pn_reply *r) {
    static lst_table tabs[LST_TABLES];
    int n = lst_parse_tables(r, tabs, LST_TABLES, 0), i, k;
    T.have_tab = 0;
    for (i = 0; i < n; i++) if (s_eq(tabs[i].id, T.tid)) {
        T.tab = tabs[i]; T.have_tab = 1;
        s_cpy(T.key, tabs[i].key, sizeof T.key);
        T.seats = tabs[i].seats;
        T.seat = -1;
        for (k = 0; k < tabs[i].seats; k++) {
            s_cpy(T.names[k], tabs[i].seated[k], 16);
            if (s_ieq(tabs[i].seated[k], A.me)) T.seat = k;
        }
    }
}
/* The table as the server has it now. A table that was open when it was first read may have filled and started
 * since, so the screen asks again, and a changed table asks for its view. */
static void on_tab_poll(void *ctx, const pn_reply *r) {
    int was_open;
    if (UNGEN(ctx) != T.gen) return;
    was_open = T.have_tab && s_eq(T.tab.status, "open");
    take_tab(r);
    if (was_open != (T.have_tab && s_eq(T.tab.status, "open"))) ask_view(0);
}
static void refresh_table(void) {
    if (!T.open) return;
    pn_req("LST", on_tab_poll, GEN(T.gen));
    ask_view(0);
}

/* ---- polling -------------------------------------------------------------------------------------------------- */
static void on_poll_view(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != T.gen) return;
    T.busy = 0;
    if (pn_ok(r)) apply_view(r);
}
static void on_sin(void *ctx, const pn_reply *r) {
    int any, i, join = 0;
    if (UNGEN(ctx) != T.gen) return;
    any = take_events(r, 0);
    if (any) ask_turns();
    if (any || T.need_view) {
        T.need_view = 0;
        for (i = 0; i < r->n; i++) {
            const char *l = r->lines[i];
            if (strstr(l, " JOIN ") || strstr(l, " LEAVE ") || strstr(l, " START") || strstr(l, " END ") || strstr(l, " INVITE ") || strstr(l, " UNINVITE ")) join = 1;
        }
        if (join) pn_req("LST", on_tab_poll, GEN(T.gen));
        ask_view(on_poll_view);
        return;
    }
    T.busy = 0;
}
static void poll(void) {
    char l[32];
    if (T.busy || !T.open || !A.up) return;
    T.busy = 1;
    s_fmt(l, sizeof l, "SIN %s", T.tid);
    pn_req(l, on_sin, GEN(T.gen));
}

/* ---- moves -------------------------------------------------------------------------------------------------- */
#define DONES 8
static struct { tb_done_fn fn; char final[100]; int used; } dones[DONES];
static void on_move_view(void *ctx, const pn_reply *r) {
    int k = UNGEN(ctx) & 7, gen = UNGEN(ctx) >> 3;
    tb_done_fn fn = dones[k].fn;
    char final[100];
    s_cpy(final, dones[k].final, sizeof final);
    dones[k].used = 0;
    if (gen != (T.gen & 0xfffffff)) return;
    if (pn_ok(r)) apply_view(r);
    if (fn) fn(final);
    pf_redraw();
}
static int done_slot(tb_done_fn fn, const char *final) {
    int k;
    for (k = 0; k < DONES && dones[k].used; k++) {}
    if (k == DONES) k = 0;
    dones[k].used = 1; dones[k].fn = fn;
    s_cpy(dones[k].final, final, sizeof dones[k].final);
    return k;
}
static void on_move(void *ctx, const pn_reply *r) {
    int k = UNGEN(ctx) & 7, gen = UNGEN(ctx) >> 3;
    char l[32];
    if (gen != (T.gen & 0xfffffff)) { dones[k].used = 0; return; }
    s_cpy(dones[k].final, r->final, sizeof dones[k].final);
    if (!pn_ok(r)) { char m[160]; pn_err_text(r->final, m, sizeof m); app_plain(m, sizeof m); ui_toast(m, 0); }
    if (take_events(r, 0)) ask_turns();
    /* after a move the board has the keys again, never a button that ends the turn */
    if (ui_focused() != T.board_id && !app_modal_open() && !T.chat_up && !T.menu_up) ui_focus(T.board_id);
    s_fmt(l, sizeof l, "VUE %s %s", T.tid, T.geo ? "MTC" : "GMTC");
    pn_req(l, on_move_view, GEN(((T.gen & 0xfffffff) << 3) | k));
}
static void send_move(const char *line, tb_done_fn fn) {
    int k = done_slot(fn, "");
    pn_req(line, on_move, GEN(((T.gen & 0xfffffff) << 3) | k));
}
void tb_mov(const char *tokens, tb_done_fn fn) { char l[96]; s_fmt(l, sizeof l, "MOV %s %s", T.tid, tokens); send_move(l, fn); }
void tb_und(void) { char l[24]; s_fmt(l, sizeof l, "UND %s", T.tid); send_move(l, 0); }
void tb_end(void) { char l[24]; s_fmt(l, sizeof l, "END %s", T.tid); send_move(l, 0); }
void tb_chk(const char *tokens, pn_reply_fn fn, void *ctx) { char l[96]; s_fmt(l, sizeof l, "CHK %s %s", T.tid, tokens); pn_req(l, fn, ctx); }

/* ---- opening and closing ----------------------------------------------------------------------------------- */
static void on_history(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != T.gen) return;
    take_events(r, 1);
    refresh_table();        /* what happened while the table was opening is in these events, not in the first reading */
    ask_notes();
    ask_turns();
    pf_timer(T_POLL, 1000);
    pf_timer(T_CLOCK, 1000);
}
static void on_first_view(void *ctx, const pn_reply *r) {
    char l[32];
    s_words w;
    if (UNGEN(ctx) != T.gen) return;
    if (!pn_ok(r)) { ui_toast("That table isn't here any more.", 0); return; }
    s_split(&w, r->n ? r->lines[0] : "");
    if (!T.key[0]) s_cpy(T.key, s_word(&w, 1), sizeof T.key);
    T.g = game_for(T.key);
    if (!T.g) { T.soon = 1; return; }       /* a game Play has no board for yet: the table says so */
    if (T.g->open) T.g->open();
    apply_view(r);
    {
        char lab[96];
        s_fmt(lab, sizeof lab, "ParlorNet Play. %s, table %s.", app_game_name(T.key), T.tid);
        pf_label(lab);
    }
    s_fmt(l, sizeof l, "SIN %s 0", T.tid);
    pn_req(l, on_history, GEN(T.gen));
}
static void on_open_tab(void *ctx, const pn_reply *r) {
    char l[32];
    if (UNGEN(ctx) != T.gen) return;
    take_tab(r);
    if (T.seat < 0) { s_fmt(l, sizeof l, "SEE %s", T.tid); app_send(l); }
    s_fmt(l, sizeof l, "VUE %s GMTC", T.tid);
    pn_req(l, on_first_view, GEN(T.gen));
}

void table_open(const char *tid) {
    if (A.screen == SC_TABLE && s_eq(T.tid, tid) && T.open) return;
    table_close();
    memset(&T, 0, sizeof T);
    {
        static int gens;
        T.gen = ++gens;
    }
    eq_n = 0; eq_due = 0; vq_have = 0;
    s_cpy(T.tid, tid, sizeof T.tid);
    T.open = 1; T.seat = -1; T.seats = 2; T.last_join = -1; T.c.turn = -1;
    T.say_f.kind = 3;
    T.say_f.max = 60; T.note_f.max = 48; T.invite_f.max = 12;
    T.board_id = ui_id("board", 0);
    A.screen = SC_TABLE;
    pn_req("LST", on_open_tab, GEN(T.gen));
    app_ask_chat();                 /* the server may have changed what players may say */
    ui_focus(T.board_id);
    pf_redraw();
}

void table_close(void) {
    char l[32];
    if (!T.open) return;
    if (T.g && T.g->close) T.g->close();
    if (T.seat < 0 && A.up) { s_fmt(l, sizeof l, "LVE %s", T.tid); app_send(l); }
    if (pf_is_fullscreen()) pf_fullscreen(0);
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
            if (T.have_tab && s_eq(T.tab.status, "open")) pn_req("LST", on_tab_poll, GEN(T.gen));    /* a waiting table fills on its own */
        }
        pf_timer(T_POLL, 1000);
    }
    else if (id == T_CLOCK) { pf_redraw(); pf_timer(T_CLOCK, 1000); }
    else if (id == T_TURNS) ask_turns();
}

/* ---- the actions of the table itself ------------------------------------------------------------------------ */
static void resign_answer(int yes) {
    char l[24];
    if (!yes || !T.open) return;
    s_fmt(l, sizeof l, "RES %s", T.tid);
    send_move(l, 0);
}
static void on_left(void *ctx, const pn_reply *r) { (void)ctx; (void)r; app_go("#/lobby"); }
static void stand_up(void) {
    char l[24];
    s_fmt(l, sizeof l, "LVE %s", T.tid);
    T.seat = -2;                /* no LVE again on closing */
    pn_req(l, on_left, 0);
}
static void on_invited(void *ctx, const pn_reply *r) {
    char m[160];
    (void)ctx;
    if (pn_ok(r)) s_fmt(m, sizeof m, strstr(r->final, "offline") ? "The invitation is sent. That player isn't online now, so it waits." : "The invitation is sent.");
    else pn_err_text(r->final, m, sizeof m);
    ui_toast(m, pn_ok(r));
    T.need_view = 1;
    if (!pn_ok(r)) refresh_table();      /* a refusal such as "the table is not open" means the screen is out of date */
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
    char l[40];
    s_fmt(l, sizeof l, "INV %s %s", T.tid, who);
    pn_req(l, on_invited, 0);
}
/* a reply to a typed command: its INF lines are private to this player and show in the chat window, and a DLG asks
 * first before something that can't be taken back */
static char dlg_kind[16], dlg_table[16];
static void dlg_answer(int yes) {
    char l[64];
    if (!yes || !dlg_kind[0]) return;
    if (dlg_table[0]) s_fmt(l, sizeof l, "CMD %s YES /%s", dlg_table, dlg_kind);
    else s_fmt(l, sizeof l, "CMD YES /%s", dlg_kind);
    pn_req(l, 0, 0);
    T.need_view = 1;
    poll();
}
static void on_cmd(void *ctx, const pn_reply *r) {
    char text[300], title[40];
    int i, dlg = 0, lines = 0;
    if (UNGEN(ctx) != T.gen) return;
    text[0] = 0;
    for (i = 0; i < r->n; i++) {
        const char *l = r->lines[i];
        if (pn_starts(l, "DLG ")) {
            s_words w;
            s_split(&w, l);
            s_cpy(dlg_kind, s_word(&w, 1), sizeof dlg_kind);
            s_cpy(dlg_table, s_word(&w, 2), sizeof dlg_table);
            dlg = 1;
        } else if (pn_starts(l, "INF")) {
            const char *t = l[3] == ' ' ? l + 4 : l + 3;
            lines++;
            if (*t) { if (text[0]) s_cat(text, " ", sizeof text); s_cat(text, t, sizeof text); }
        }
    }
    if (!pn_ok(r)) { pn_err_text(r->final, text, sizeof text); lines = 1; }
    app_plain(text, sizeof text);
    if (dlg) {
        s_cpy(title, s_eq(dlg_kind, "resign") ? "Resign" : s_eq(dlg_kind, "pass") ? "Pass" : s_eq(dlg_kind, "end") ? "End your turn" : "Are you sure?", sizeof title);
        app_confirm(title, text[0] ? text : "Go on?", "Yes", s_eq(dlg_kind, "resign"), dlg_answer);
        text[0] = 0;
    } else if (pn_ok(r) && (lines > 2 || (int)strlen(text) > 110)) {
        /* a long answer (the terms, the phrases, the ignored players) is read in a window that scrolls, a line to each INF */
        app_text_open("From the server");
        for (i = 0; i < r->n; i++) {
            const char *l = r->lines[i];
            if (pn_starts(l, "INF")) {
                char one[100];
                s_cpy(one, l[3] == ' ' ? l + 4 : l + 3, sizeof one);
                app_plain(one, sizeof one);
                app_text_add(one);
            }
        }
        text[0] = 0;
    }
    s_cpy(T.cmd_msg, text, sizeof T.cmd_msg);
    if (text[0] && !T.chat_up) ui_toast(text, 1);
    T.need_view = 1;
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
    char clean[64], l[96];
    int n;
    pn_clean(T.say_f.text, clean, sizeof clean);
    n = (int)strlen(clean);
    while (n && clean[n - 1] == ' ') clean[--n] = 0;
    if (!clean[0]) return;
    T.cmd_msg[0] = 0;
    if (clean[0] == '/') {
        /* a line that starts with a slash is a command, as in telnet: the server runs it */
        clean[60] = 0;
        s_fmt(l, sizeof l, "CMD %s %s", T.tid, clean);
        pn_req(l, on_cmd, GEN(T.gen));
        ui_field_set(&T.say_f, "");
        return;
    }
    clean[56] = 0;
    s_fmt(l, sizeof l, "CHT %s %s", T.tid, clean);
    T.said++;
    pn_req(l, on_said, 0);
    ui_field_set(&T.say_f, "");
    T.need_view = 1;
    poll();
}
/* preset mode: a phrase from the server's list is said by its number */
static void say_phrase(int n) {
    char l[40];
    s_fmt(l, sizeof l, "CHT %s %d", T.tid, n);
    T.said++;
    pn_req(l, on_said, 0);
    T.phr_open = 0;
    T.need_view = 1;
    poll();
}
static void on_noted(void *ctx, const pn_reply *r) {
    (void)ctx;
    if (pn_ok(r)) ui_field_set(&T.note_f, "");
    else { char m[120]; pn_err_text(r->final, m, sizeof m); ui_toast(m, 0); }
    ask_notes();
}
static void note(void) {
    char clean[64], l[96];
    pn_clean(T.note_f.text, clean, sizeof clean);
    if (!clean[0]) return;
    clean[48] = 0;
    s_fmt(l, sizeof l, "NOTE %s %s", T.tid, clean);
    pn_req(l, on_noted, 0);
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
    float s = ui_scale(), w;
    char t[160];
    int mine = tb_my_turn();
    turn_line(t, sizeof t);
    if (!t[0]) return;
    w = gx_measure(t, 15 * s, mine ? 700 : 400) + 28 * s;
    if (w > maxw) w = maxw;
    if (cx - w / 2 < 6 * s) cx = 6 * s + w / 2;
    if (cx + w / 2 > gx_w() - 6 * s) cx = gx_w() - 6 * s - w / 2;
    gx_fill(cx - w / 2, y, w, 32 * s, mine ? UI_ACCENT : 0x0c0e11, mine ? 0.95f : 0.75f, 16 * s);
    ui_clip(cx - w / 2 + 10 * s, y, w - 20 * s, 32 * s);
    gx_text(t, cx, y + 16 * s, 15 * s, mine ? 700 : 400, mine ? UI_ACCENT_INK : 0xf2f2f2, 1, GX_CENTER);
    ui_unclip();
}

/* the game's actions, laid out in a column (vertical) or in rows; returns the height used */
static float actions(float x, float y, float w, int vertical, int draw, int *count) {
    float s = ui_scale(), y0 = y, bh = 44 * s, gap = 8 * s, cx = x;
    g_action acts[GA_ACTIONS];
    char line[200];
    int n = 0, i;
    line[0] = 0;
    if (T.g && T.g->actions) n = T.g->actions(acts, line, sizeof line);
    if (count) *count = n;
    if (line[0]) {
        float h = ui_para(line, x, y, w, 14 * s, 400, UI_INK, draw);
        y += h + 6 * s;
    }
    for (i = 0; i < n; i++) {
        g_action *a = &acts[i];
        int kind = a->kind == GA_PRIMARY ? UI_PRIMARY : a->kind == GA_DANGER ? UI_DANGER_B : a->kind == GA_ON ? UI_ON : a->kind == GA_SMALL ? UI_SMALL : UI_PLAIN;
        if (a->kind == GA_SLIDER) {
            float lw = 70 * s, sw = vertical ? w : (w > 420 * s ? 360 * s : w);
            char v[48];
            if (!vertical && cx > x) { cx = x; y += bh + gap; }
            if (draw) {
                s_fmt(v, sizeof v, "%s %d", a->label, a->value ? *a->value : 0);
                gx_text(v, x, y + 18 * s, 13.5f * s, 600, UI_INK, 1, GX_LEFT);
                if (a->value && ui_slider(ui_id("gslide", a->id), x + lw, y, sw - lw, 36 * s, a->label, a->value, a->min, a->max) && T.g->act) T.g->act(a->id);
            }
            y += 40 * s;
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
    if (!T.tab.pub) s_cat(t, "A private table: only invited players can sit down. ", sizeof t);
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
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W < 584 * s ? W - 24 * s : 560 * s, h = H - 48 * s, y, off, listh, content, tw;
    int closed = 0, i;
    ui_rect in;
    if (h > 700 * s) h = 700 * s;
    in = ui_modal_begin(ui_id("chat", 0), w, h, T.chat_tab ? "Notes" : "Table talk", &closed);
    /* the two tabs */
    tw = (in.w - 8 * s) / 2;
    gx_fill(in.x, in.y, in.w, 42 * s, 0x14181c, 1, 10 * s);
    if (ui_button(ui_id("chat", 1), in.x + 4 * s, in.y + 4 * s, tw - 4 * s, 34 * s, "Table talk", T.chat_tab == 0 ? UI_PLAIN : UI_QUIET, 1)) T.chat_tab = 0;
    if (ui_button(ui_id("chat", 2), in.x + 4 * s + tw, in.y + 4 * s, tw - 4 * s, 34 * s, "Notes", T.chat_tab == 1 ? UI_PLAIN : UI_QUIET, 1)) { T.chat_tab = 1; ask_notes(); }
    y = in.y + 54 * s;
    listh = in.h - 54 * s - 56 * s;
    if (T.chat_tab == 0) {
        /* under the list: what the server said about a command, and the Report button */
        float mh = T.cmd_msg[0] ? ui_para(T.cmd_msg, 0, 0, in.w - 100 * s, 13.5f * s, 400, UI_INK, 0) : 0, rh = (mh > 28 * s ? mh : 28 * s) + 8 * s;
        listh -= rh;
        if (T.cmd_msg[0]) ui_para(T.cmd_msg, in.x, y + listh + 4 * s, in.w - 100 * s, 13.5f * s, 400, UI_INK, 1);
        if (ui_button(ui_id("chat", 9), in.x + in.w - 88 * s, y + listh + 4 * s, 88 * s, 28 * s, "Report", UI_PLAIN, 1)) app_report_open("", T.tid);
        content = 0;
        for (i = 0; i < T.nlog; i++) content += log_item(&T.log[i], i, 0, 0, in.w - 14 * s, 0);
        if (T.log_follow) { T.log_follow = 0; }
        off = ui_scroll_begin(ui_id("chat", 3), in.x, y, in.w, listh, content);
        {
            float yy = y + off;
            if (!T.nlog) gx_text("Nothing said yet.", in.x, yy + 12 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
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
    } else {
        content = T.nnotes * 30 * s + 20 * s;
        off = ui_scroll_begin(ui_id("chat", 6), in.x, y, in.w, listh, content);
        {
            float yy = y + off;
            if (T.notes_loaded && !T.nnotes) gx_text("No notes yet.", in.x, yy + 12 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
            for (i = 0; i < T.nnotes; i++) {
                ui_seg seg[4];
                int n = 0;
                static char when[NOTES][28];
                s_fmt(when[i], 28, "%s ", T.notes[i].when);
                seg[n].text = when[i]; seg[n].link = 0; seg[n].color = UI_MUTED; seg[n].weight = 400; n++;
                if (T.notes[i].who[0]) {
                    seg[n].text = T.notes[i].who; seg[n].link = APP_LINK(T.notes[i].who); seg[n].color = UI_INK; seg[n].weight = 700; n++;
                    seg[n].text = ": "; seg[n].link = 0; seg[n].color = UI_INK; seg[n].weight = 700; n++;
                }
                seg[n].text = T.notes[i].text; seg[n].link = 0; seg[n].color = UI_INK; seg[n].weight = 400; n++;
                yy += app_rich(seg, n, in.x, yy, in.w - 14 * s, 13.5f * s, 1) + 6 * s;
            }
        }
        ui_scroll_end();
        if (T.seat >= 0 && A.chat_mode == APP_CHAT_OPEN &&
            (ui_field(ui_id("chat", 7), in.x, in.y + in.h - 44 * s, in.w - 90 * s, 44 * s, &T.note_f, "Add a note", "Add a note") ||
             ui_button(ui_id("chat", 8), in.x + in.w - 82 * s, in.y + in.h - 44 * s, 82 * s, 44 * s, "Note", UI_PRIMARY, 1))) note();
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
        if (ui_button(ui_id("tmenu", 3), in.x, y, in.w, bh, pf_is_fullscreen() ? "Leave full screen" : "Full screen", UI_PLAIN, 1)) { T.menu_up = 0; pf_fullscreen(!pf_is_fullscreen()); }
        y += bh + 8 * s;
    }
    if (T.seat >= 0 && !T.over && T.started && T.have_tab && s_eq(T.tab.status, "playing")) {
        /* resigning is out of the way, and asks first */
        if (ui_button(ui_id("tmenu", 6), in.x, y, in.w, bh, "Resign", UI_SMALL, 1)) {
            T.menu_up = 0;
            app_confirm("Resign this game?", "Your opponent wins. Leaving the table does not resign: your seat waits for you.", "Resign", 1, resign_answer);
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
            pf_fullscreen(!pf_is_fullscreen());
        tx -= ib + 6 * s;
    }
    if (A.chat_mode != APP_CHAT_OFF) {
        if (ui_icon_button(ui_id("table", 4), tx, y, ib, GX_I_CHAT, T.unread ? "Table talk, new messages" : "Table talk", T.unread)) {
            T.chat_up = 1; T.unread = 0; T.chat_tab = 0; T.phr_open = 0; ui_focus(0);
        }
    }
    return tx - 8 * s;
}
/* the way back and the table's name; returns its right edge */
static float title(float x, float y, float maxw) {
    float s = ui_scale(), ib = 44 * s;
    char lab[48];
    if (ui_icon_button(ui_id("table", 1), x, y, ib, GX_I_BACK, "Back to the lobby", 0)) app_go("#/lobby");
    ui_clip(x + ib + 8 * s, y, maxw - ib - 8 * s, ib);
    gx_text(app_game_name(T.key), x + ib + 10 * s, y + 14 * s, 16 * s, 600 | TX_SERIF, UI_HEAD, 1, GX_LEFT);
    s_fmt(lab, sizeof lab, "Table %s", T.tid);
    gx_text(lab, x + ib + 10 * s, y + 33 * s, 12.5f * s, 400, UI_MUTED, 1, GX_LEFT);
    ui_unclip();
    return x + ib + 10 * s + gx_measure(app_game_name(T.key), 16 * s, 600 | TX_SERIF) + 16 * s;
}

static ui_rect ui_rect_of(float x, float y, float w, float h) { ui_rect r; r.x = x; r.y = y; r.w = w; r.h = h; return r; }
/* The layout. The board takes the whole canvas but a small margin, and nothing sits beside it. Everything else lies
 * over its corners, where the perspective leaves the canvas empty. On a wide screen the way back and the players are
 * in the top left corner, and the table's tools and the game's actions in the top right. On a tall screen, or where a
 * corner would not hold what goes in it, a slim strip across the top holds the way back, the tools and the players,
 * and another under the board holds the actions. */
typedef struct { int strips, cols; float cw, rw, top, bottom, chip_h, chips; ui_rect board; } layout_t;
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
static layout_t choose(float W, float H, float aw, float ah, int n, float tilt) {
    float s = ui_scale(), m = 6 * s, pad = 10 * s;
    layout_t L;
    memset(&L, 0, sizeof L);
    if (W >= H * 1.15f) {
        float f = fit(ui_rect_of(m, m, W - 2 * m, H - 2 * m), aw, ah), sx = (W - aw * f) / 2, lh, rh, over;
        L.cw = clampf(sx - 4 * s, 150 * s, 210 * s);
        L.rw = clampf(sx - 4 * s, 156 * s, 230 * s);
        lh = m + 44 * s + 14 * s + chips_h(n, L.cw, 1);
        rh = m + 44 * s + 10 * s + actions(0, 0, L.rw, 1, 0, 0);
        /* a flat board fills its corners, and a tilted one leaves them empty, so only it may have something over them */
        over = (L.cw > L.rw ? L.cw : L.rw) + m - sx;
        if (lh <= H - m && rh <= H - m && (over <= 0 || (tilt >= 15 && over <= 70 * s))) {
            L.board = ui_rect_of(m, m, W - 2 * m, H - 2 * m);
            return L;
        }
    }
    {
        float avail = W - 2 * m;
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
    }
    return L;
}

/* the table of a game Play has no board for yet */
static void soon_draw(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W - 32 * s > 480 * s ? 480 * s : W - 32 * s, x = (W - w) / 2, y = H * 0.22f, top;
    int id = ui_id("card", 41);
    char t[64];
    title(10 * s, 10 * s, W - 20 * s);
    s_fmt(t, sizeof t, "%s is coming soon", app_game_name(T.key));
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
    L = choose(W, H, aw, ah, n, sc.view.tilt);
    b = L.board;
    if (L.strips) {
        /* the board takes the height it needs, the actions come right under it, and the two sit in the middle of the room */
        float need = fit(b, aw, ah) * ah, room = H - (L.top - L.chips) - m, acts = L.bottom - m, start;
        if (b.h > need) {
            b.h = need;
            start = (L.top - L.chips) + (room - L.chips - need - acts) / 2;
            if (start < L.top - L.chips) start = L.top - L.chips;
            b.y = start + L.chips;
            chips_y = start;
        }
    }
    if (sc.top_room) { b.y += 38 * s; b.h -= 38 * s; }     /* the line about the move has its own room above this board */
    T.board = b;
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
        float y = m;
        title(m, y, L.cw + 70 * s);
        y += ib + 14 * s;
        for (i = 0; i < n; i++)
            y += player_chip(i, m, y, L.cw, (L.cw < 210 * s ? 52 : T.clients[i][0] ? 58 : 40) * s, 1) + 6 * s;
        tools(W - m, m);
        actions(W - m - L.rw, m + ib + 10 * s, L.rw, 1, 1, 0);
    } else {
        float pw = ((W - 2 * m) - (L.cols - 1) * 6 * s) / L.cols, y = chips_y >= 0 ? chips_y : m + ib + 6 * s;
        title(m, m, W - 2 * m - 3 * (ib + 6 * s));
        tools(W - m, m);
        for (i = 0; i < n; i++) player_chip(i, m + (i % L.cols) * (pw + 6 * s), y + (i / L.cols) * (L.chip_h + 6 * s), pw, L.chip_h, 1);
        actions(10 * s, b.y + b.h + 4 * s, W - 20 * s, 0, 1, 0);
    }
    /* the line about the move, at the board's top edge, with little between */
    if (T.g) {
        float py2 = sc.top_room ? b.y - 36 * s : py - 36 * s;
        if (py2 < (L.strips && !sc.top_room ? b.y : m)) py2 = L.strips && !sc.top_room ? b.y : m;
        pill(px, py2, W - 2 * m);
        if (T.g->overlay) T.g->overlay(b.x, b.y, b.w, b.h);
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
        if ((key == 'f' || key == 'F') && !(mods & (PN_CTRL | PN_CMD | PN_ALT)) && pf_has(PF_FULLSCREEN)) { pf_fullscreen(!pf_is_fullscreen()); return 1; }
        if (key == PN_K_ESC && pf_is_fullscreen()) { pf_fullscreen(0); return 1; }
    }
    return 0;
}
void table_pointer_any(void) {}
int table_wheel(float x, float y, float dx, float dy, int mods) {
    ui_rect b = T.board;
    if (!T.g || !T.g->wheel || T.chat_up || T.menu_up || app_modal_open()) return 0;
    if (x < b.x || y < b.y || x >= b.x + b.w || y >= b.y + b.h) return 0;
    if (T.g->wheel(x, y, dx, dy, mods)) { pf_redraw(); return 1; }
    return 0;
}
