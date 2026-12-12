/* ParlorNet Play's core: the lobby, the activity and the leaderboard.
 *
 * The lobby lists the tables (yours first, then those where a person waits, then the bot's open tables, then the
 * games being played), your invitations, who is online, the latest turns and the first five on the leaderboard,
 * and has the form to start a table. It asks for them again every four seconds while it shows (LIST clients,
 * INVITATIONS, WHO), and for the turns and the scores every 45 seconds (FEED, TOP). */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"
#include "lists.h"
#include "game.h"

#define FEED_SECS 45

static const char *BOTS[4] = {"bot", "bot1", "bot2", "bot3"};
static const char *TURN_VAL[6] = {"5m", "15m", "1h", "1d", "3d", "5d"};
static const char *TURN_NAME[6] = {"5 minutes", "15 minutes", "1 hour", "1 day", "3 days", "5 days"};

static struct {
    int gen;
    lst_table tabs[LST_TABLES];
    int ntabs, more, have_tabs;
    struct { char id[12], key[24], from[16]; } inv[16];
    int ninv;
    struct { char name[16]; int idle, bot; } who[64];
    int nwho;
    lst_turn feed[30];
    int nfeed, feed_none;       /* feed_none: the server keeps no turns */
    double feed_at, top_at;
    lst_score top[50];
    int ntop, top_none, top_count;
    /* the form */
    int pick, rules, players, turn, priv, nobot, busy, ready;    /* nobot: Play the bot unchecked */
    char msg[160];
    int score_game;             /* the leaderboard's game: 0 all, else 1 + its index among the games */
} L;

/* ---- the replies ---------------------------------------------------------------------------------------------- */
static void on_tabs(void *ctx, const pn_reply *r);
static void ask_lobby(void);
static void on_lst_clients(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != L.gen) return;
    if (!pn_ok(r)) { pn_req("LIST", on_tabs, GEN(L.gen)); return; }
    on_tabs(ctx, r);
}
static int mine(const lst_table *t) { int i; for (i = 0; i < t->seats; i++) if (s_ieq(t->seated[i], A.me)) return 1; return 0; }
static int rank_of(const lst_table *t) {
    if (!s_eq(t->status, "open")) return 2;
    return t->pub && t->filled > 0 && t->nbots == t->filled ? 1 : 0;
}
static int before(const lst_table *a, const lst_table *b) {
    if (mine(a) != mine(b)) return mine(a);
    if (rank_of(a) != rank_of(b)) return rank_of(a) < rank_of(b);
    return s_num(a->id) < s_num(b->id);
}
static void on_tabs(void *ctx, const pn_reply *r) {
    int i, j;
    if (UNGEN(ctx) != L.gen) return;
    L.ntabs = lst_parse_tables(r, L.tabs, LST_TABLES, &L.more);
    L.have_tabs = 1;
    for (i = 0; i < L.ntabs; i++) app_remember_game(L.tabs[i].id, L.tabs[i].key);
    for (i = 1; i < L.ntabs; i++) {
        lst_table t = L.tabs[i];
        for (j = i - 1; j >= 0 && before(&t, &L.tabs[j]); j--) L.tabs[j + 1] = L.tabs[j];
        L.tabs[j + 1] = t;
    }
}
static void on_ivl(void *ctx, const pn_reply *r) {
    int i;
    if (UNGEN(ctx) != L.gen) return;
    L.ninv = 0;
    for (i = 0; i < r->n && L.ninv < 16; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "INVITATION") || w.n < 5) continue;
        s_cpy(L.inv[L.ninv].id, w.w[1], 12); s_cpy(L.inv[L.ninv].key, w.w[2], 24); s_cpy(L.inv[L.ninv].from, w.w[4], 16);
        L.ninv++;
    }
}
static void on_who(void *ctx, const pn_reply *r) {
    int i, k;
    if (UNGEN(ctx) != L.gen) return;
    L.nwho = 0;
    for (i = 0; i < r->n && L.nwho < 64; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "PLAYER") || w.n < 2) continue;
        s_cpy(L.who[L.nwho].name, w.w[1], 16);
        L.who[L.nwho].idle = 0; L.who[L.nwho].bot = 0;
        for (k = 2; k < w.n; k++) {
            if (s_starts(w.w[k], "idle=")) L.who[L.nwho].idle = (int)s_num(w.w[k] + 5);
            if (s_eq(w.w[k], "bot")) L.who[L.nwho].bot = 1;
        }
        L.nwho++;
    }
}
static void on_feed(void *ctx, const pn_reply *r) {
    int i;
    if (UNGEN(ctx) != L.gen) return;
    L.feed_none = !pn_ok(r);
    L.nfeed = L.feed_none ? 0 : lst_parse_turns(r, L.feed, 30);
    for (i = 0; i < L.nfeed; i++) s_cpy(L.feed[i].key, app_game_of_table(L.feed[i].tid), sizeof L.feed[i].key);
}
static void on_top(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != L.gen) return;
    L.top_none = !pn_ok(r);
    L.ntop = L.top_none ? 0 : lst_parse_top(r, L.top, 50);
    { char c[16]; pn_field(r->final, 1, c, sizeof c); L.top_count = pn_ok(r) ? (int)s_num(c) : 0; }
}

static void ask_feed(void) {
    char line[24];
    L.feed_at = pf_now_ms();
    s_fmt(line, sizeof line, "FEED\t%d", A.screen == SC_ACTIVITY ? 30 : 5);
    pn_req(line, on_feed, GEN(L.gen));
}
static void ask_top(void) {
    char line[64];
    L.top_at = pf_now_ms();
    if (A.screen == SC_SCORES && L.score_game > 0 && L.score_game <= A.ngam) s_fmt(line, sizeof line, "TOP\t50\tgame=%s", A.gam[L.score_game - 1].key);
    else s_fmt(line, sizeof line, "TOP\t%d", A.screen == SC_SCORES ? 50 : 5);
    pn_req(line, on_top, GEN(L.gen));
}
static void ask_lobby(void) {
    pn_req("LIST\tclients", on_lst_clients, GEN(L.gen));
    pn_req("INVITATIONS", on_ivl, GEN(L.gen));
    pn_req("WHO", on_who, GEN(L.gen));
    if (pf_now_ms() - L.feed_at > FEED_SECS * 1000 || !L.feed_at) ask_feed();
    if (pf_now_ms() - L.top_at > FEED_SECS * 1000 || !L.top_at) ask_top();
}

void lobby_open(int screen) {
    int was = A.screen;
    if (!L.ready) { L.ready = 1; L.turn = 3; }      /* a day a turn */
    A.screen = screen;
    if (was != screen) { L.gen++; L.feed_at = 0; L.top_at = 0; L.nfeed = 0; L.ntop = 0; L.feed_none = 0; L.top_none = 0; ui_focus(0); }
    if (screen == SC_LOBBY) { ask_lobby(); pf_timer(T_LOBBY, 4000); pf_label("ParlorNet Play. The lobby."); }
    else if (screen == SC_ACTIVITY) { ask_feed(); pf_timer(T_FEED, FEED_SECS * 1000); pf_label("ParlorNet Play. Activity."); }
    else { ask_top(); pf_label("ParlorNet Play. The leaderboard."); }
    pf_redraw();
}
void lobby_close(void) { L.gen++; }

static int visible = 1;
void lobby_visible(void) {
    visible = 1;
    if (A.screen == SC_ACTIVITY && pf_now_ms() - L.feed_at > FEED_SECS * 1000) ask_feed();
}
void lobby_timer(int id) {
    if (id == T_LOBBY && A.screen == SC_LOBBY && A.up) { ask_lobby(); pf_timer(T_LOBBY, 4000); }
    if (id == T_FEED && A.screen == SC_ACTIVITY && A.up) { ask_feed(); pf_timer(T_FEED, FEED_SECS * 1000); }
    (void)visible;
}

/* ---- joining and starting --------------------------------------------------------------------------------------- */
static char join_tid[12];
static void on_join(void *ctx, const pn_reply *r) {
    char route[32];
    if (UNGEN(ctx) != L.gen) return;
    if (pn_ok(r)) { s_fmt(route, sizeof route, "#/table/%s", join_tid); app_go(route); return; }
    pn_err_text(r->final, L.msg, sizeof L.msg);
    ask_lobby();
}
static void join(const char *tid) {
    char line[32];
    s_cpy(join_tid, tid, sizeof join_tid);
    s_fmt(line, sizeof line, "JOIN\t%s", tid);
    pn_req(line, on_join, GEN(L.gen));
}
static char new_tid[12];
static int new_bots;
static void on_new_joined(void *ctx, const pn_reply *r) {
    char route[32], line[40];
    int i;
    (void)r;
    if (UNGEN(ctx) != L.gen) return;
    for (i = 0; i < new_bots && i < 4; i++) { s_fmt(line, sizeof line, "INVITE\t%s\t%s", new_tid, BOTS[i]); app_send(line); }
    L.busy = 0;
    s_fmt(route, sizeof route, "#/table/%s", new_tid);
    app_go(route);
}
static void on_new(void *ctx, const pn_reply *r) {
    char line[32];
    if (UNGEN(ctx) != L.gen) return;
    if (!pn_ok(r)) { L.busy = 0; pn_err_text(r->final, L.msg, sizeof L.msg); return; }
    pn_field(r->final, 1, new_tid, sizeof new_tid);
    s_fmt(line, sizeof line, "JOIN\t%s", new_tid);
    pn_req(line, on_new_joined, GEN(L.gen));
}

/* the distinct games, in the server's order: their indices into A.gam */
static int distinct(int *out) {
    int i, j, n = 0;
    for (i = 0; i < A.ngam; i++) {
        for (j = 0; j < n && !s_eq(A.gam[out[j]].key, A.gam[i].key); j++) {}
        if (j == n) out[n++] = i;
    }
    return n;
}
static void start_table(void) {
    int idx[APP_GAMES], n = distinct(idx), i, k = 0, g, players;
    char line[96];
    const app_game *base, *rules[8];
    if (!n || L.busy) return;
    if (L.pick >= n) L.pick = 0;
    base = &A.gam[idx[L.pick]];
    if (!game_for(base->key)) return;
    for (i = 0; i < A.ngam && k < 8; i++) if (s_eq(A.gam[i].key, base->key)) rules[k++] = &A.gam[i];
    g = L.rules < k ? L.rules : 0;
    players = base->min + L.players;
    if (players > base->max) players = base->max;
    s_fmt(line, sizeof line, "NEW\t%s\t%s\tturn=%s", base->key, rules[g]->rules, TURN_VAL[L.turn]);
    if (L.priv) s_cat(line, "\tvis=private", sizeof line);
    if (base->max > base->min) { s_cat(line, "\tplayers=", sizeof line); s_cati(line, players, sizeof line); }
    new_bots = !L.nobot ? players - 1 : 0;
    L.busy = 1; L.msg[0] = 0;
    pn_req(line, on_new, GEN(L.gen));
}

/* ---- drawing helpers -------------------------------------------------------------------------------------------- */
static float badge(const char *t, float x, float y, unsigned bg, unsigned ink) {
    float s = ui_scale(), w = gx_measure(t, 11.5f * s, 600) + 14 * s;
    gx_fill(x, y - 9 * s, w, 18 * s, bg, 1, 9 * s);
    gx_text(t, x + w / 2, y, 11.5f * s, 600, ink, 1, GX_CENTER);
    return w;
}

/* a turn as a sentence, "ann played FRAULEIN for 65 in Grid Words with ...", with when and where under it */
static float turn_item(const lst_turn *t, int k, float x, float y, float w, float size, int draw) {
    float s = ui_scale(), h;
    char what[200], via[120], when[40], at[24];
    ui_seg seg[2];
    int pressed = -1;
    lst_via(t->prog, t->mach, via, sizeof via);
    s_fmt(what, sizeof what, " %s%s%s%s%s", t->move[0] ? t->move : "played a turn", t->key[0] ? " in " : "", t->key[0] ? app_game_name(t->key) : "", via[0] ? " " : "", via);
    seg[0].text = t->name; seg[0].link = APP_LINK(t->name); seg[0].color = 0; seg[0].weight = 600;
    seg[1].text = what; seg[1].link = 0; seg[1].color = 0; seg[1].weight = 400;
    h = app_rich(seg, 2, x, y, w, size, draw);
    app_ago(t->at, when, sizeof when);
    s_fmt(what, sizeof what, "%s%s", when, when[0] ? " at " : "");
    s_fmt(at, sizeof at, "table %s", t->tid);
    seg[0].text = what; seg[0].link = 0; seg[0].color = UI_MUTED; seg[0].weight = 400;
    seg[1].text = at; seg[1].link = ui_id("feedat", k); seg[1].color = UI_MUTED; seg[1].weight = 400;
    h += ui_rich(seg, 2, x, y + h, w, size * 0.88f, draw, &pressed) + 4 * s;
    if (pressed == 1) { char r[32]; s_fmt(r, sizeof r, "#/table/%s", t->tid); app_go(r); }
    return h;
}

static float feed_list(float x, float y, float w, int n, float size, int compact) {
    float s = ui_scale(), y0 = y;
    int i;
    if (L.feed_none) return ui_para("This server does not keep a record of turns.", x, y, w, size, 400, UI_MUTED, 1);
    if (!L.nfeed) return ui_para("Nobody has played a turn at a public table.", x, y, w, size, 400, UI_MUTED, 1);
    for (i = 0; i < L.nfeed && i < n; i++) {
        if (i) { gx_fill(x, y, w, 1 * s, 0x2a3139, 1, 0); }
        y += (compact ? 7 : 10) * s;
        y += turn_item(&L.feed[i], i, x, y, w, size, 1);
    }
    return y - y0;
}


/* a row of choices, one of them chosen; returns the new choice, wrapping as it needs */
static float choices(int base, const char **names, int n, int *chosen, float x, float y, float w) {
    float s = ui_scale(), cx = x, cy = y, h = 38 * s;
    int i;
    for (i = 0; i < n; i++) {
        float bw = gx_measure(names[i], 14 * s, 600) + 26 * s;
        if (cx > x && cx + bw > x + w) { cx = x; cy += h + 6 * s; }
        if (ui_button(ui_id("choice", base * 64 + i), cx, cy, bw, h, names[i], i == *chosen ? UI_ON : UI_PLAIN, 1)) *chosen = i;
        cx += bw + 6 * s;
    }
    return cy + h - y;
}

/* ---- the lobby ---------------------------------------------------------------------------------------------- */
static float tables_card(float x, float y, float w) {
    float s = ui_scale(), top, iw = w - 36 * s, ix = x + 18 * s;
    int i, id = ui_id("card", 1);
    char note[64];
    note[0] = 0;
    if (L.ntabs) s_fmt(note, sizeof note, L.more ? "%d open or playing, %d more not listed" : "%d open or playing", L.ntabs, L.more);
    top = card_begin(id, x, y, w, "Tables", note);
    if (L.have_tabs && !L.ntabs) top += ui_para("There are no tables. Start one and the bot will play against you.", ix, top, iw, 15 * s, 400, UI_MUTED, 1);
    for (i = 0; i < L.ntabs; i++) {
        lst_table *t = &L.tabs[i];
        int me = mine(t), k, ns = 0;
        float rh, ty = top, bw = 0, tx, nx;
        char num[16], meta[64], via[400];
        ui_seg seg[40];
        gx_box b;
        const char *act = me ? "Go to your game" : s_eq(t->status, "open") ? "Join" : "Watch";
        bw = gx_measure(act, 14 * s, 700) + 30 * s;
        /* the players, each a name that opens the profile */
        for (k = 0; k < t->seats && k < 8 && ns < 36; k++) {
            if (k) { seg[ns].text = ", "; seg[ns].link = 0; seg[ns].color = UI_MUTED; seg[ns].weight = 400; ns++; }
            if (s_eq(t->seated[k], "-")) { seg[ns].text = "(empty)"; seg[ns].link = 0; seg[ns].color = UI_MUTED; seg[ns].weight = 400; ns++; }
            else {
                seg[ns].text = t->seated[k]; seg[ns].link = APP_LINK(t->seated[k]); seg[ns].color = UI_MUTED; seg[ns].weight = 400; ns++;
                if (t->bot[k]) { seg[ns].text = " (bot)"; seg[ns].link = 0; seg[ns].color = UI_MUTED; seg[ns].weight = 400; ns++; }
            }
        }
        meta[0] = 0;
        s_fmt(meta, sizeof meta, " - %d/%d seats", t->filled, t->seats);
        if (t->turn) { char tt[24]; app_secs(t->turn, tt, sizeof tt); s_cat(meta, ", ", sizeof meta); s_cat(meta, tt, sizeof meta); s_cat(meta, " a turn", sizeof meta); }
        seg[ns].text = meta; seg[ns].link = 0; seg[ns].color = UI_MUTED; seg[ns].weight = 400; ns++;
        via[0] = 0;
        for (k = 0; k < t->seats && k < 8; k++) if (!s_eq(t->seated[k], "-") && t->client[k][0]) {
            if (via[0]) s_cat(via, "; ", sizeof via);
            s_cat(via, t->seated[k], sizeof via); s_cat(via, " ", sizeof via); s_cat(via, t->client[k], sizeof via);
        }
        tx = ix + 56 * s; nx = iw - 56 * s - bw - 24 * s;
        rh = 22 * s + ui_rich(seg, ns, 0, 0, nx, 13.5f * s, 0, 0) + (via[0] ? ui_para(via, 0, 0, nx, 13.5f * s, 400, UI_MUTED, 0) : 0) + 20 * s;
        if (rh < 64 * s) rh = 64 * s;
        memset(&b, 0, sizeof b);
        b.color = me ? 0x241f17 : 0x1a1f24; b.radius = 10 * s; b.line = 1 * s; b.edge = me ? 0x6b5426 : 0x2b333c;
        gx_rect(ix, ty, iw, rh, &b);
        s_fmt(num, sizeof num, "#%s", t->id);
        gx_text(num, ix + 46 * s, ty + rh / 2, 14 * s, 400, UI_MUTED, 1, GX_RIGHT);
        {
            float gx = tx + gx_text(app_game_name(t->key), tx, ty + 20 * s, 15.5f * s, 600, UI_INK, 1, GX_LEFT) + 6 * s;
            if (!t->pub) gx += badge("private", gx, ty + 20 * s, 0x30373f, 0xd9dee4) + 6 * s;
            if (s_eq(t->status, "open")) badge("open", gx, ty + 20 * s, 0x30373f, 0xd9dee4);
        }
        {
            float my = ty + 32 * s;
            my += app_rich(seg, ns, tx, my, nx, 13.5f * s, 1);
            if (via[0]) ui_para(via, tx, my, nx, 13.5f * s, 400, UI_MUTED, 1);
        }
        if (!game_for(t->key)) {
            if (ui_button_off(ui_id("tabact", (int)s_num(t->id)), ix + iw - bw - 12 * s, ty + (rh - 40 * s) / 2, bw, 40 * s, act, 1, APP_NOT_HERE))
                app_not_here(app_game_name(t->key));
        } else if (ui_button(ui_id("tabact", (int)s_num(t->id)), ix + iw - bw - 12 * s, ty + (rh - 40 * s) / 2, bw, 40 * s, act, me ? UI_PRIMARY : UI_PLAIN, 1)) {
            if (me || !s_eq(t->status, "open")) { char r[32]; s_fmt(r, sizeof r, "#/table/%s", t->id); app_go(r); }
            else join(t->id);
        }
        top += rh + 8 * s;
    }
    return card_end(id, top) - y;
}

static float new_card(float x, float y, float w) {
    float s = ui_scale(), top, iw = w - 36 * s, ix = x + 18 * s, cx, cy, gh = 58 * s, gw;
    int id = ui_id("card", 2), idx[APP_GAMES], n = distinct(idx), i, per, k = 0;
    const app_game *base = 0, *rules[8];
    top = card_begin(id, x, y, w, "Start a table", 0);
    if (L.pick >= n || (n && !game_for(A.gam[idx[L.pick]].key))) {
        /* the first game with a board here */
        for (L.pick = 0; L.pick < n && !game_for(A.gam[idx[L.pick]].key); L.pick++) {}
        if (L.pick == n) L.pick = 0;
    }
    per = (int)((iw + 8 * s) / (150 * s + 8 * s));
    if (per < 1) per = 1;
    gw = (iw - (per - 1) * 8 * s) / per;
    for (i = 0; i < n; i++) {
        const app_game *g = &A.gam[idx[i]];
        char sub[48];
        cx = ix + (i % per) * (gw + 8 * s); cy = top + (i / per) * (gh + 8 * s);
        if (g->min == g->max) s_fmt(sub, sizeof sub, "%d players", g->min); else s_fmt(sub, sizeof sub, "%d-%d players", g->min, g->max);
        if (game_for(g->key)) {
            char lab[80];
            gx_box b;
            memset(&b, 0, sizeof b);
            b.color = L.pick == i ? 0x2b2518 : UI_CARD2; b.radius = 9 * s; b.line = (L.pick == i ? 2 : 1) * s; b.edge = L.pick == i ? UI_ACCENT : UI_LINE;
            gx_rect(cx, cy, gw, gh, &b);
            s_fmt(lab, sizeof lab, "%s, %s", g->name, sub);
            if (ui_button(ui_id("game", i), cx, cy, gw, gh, lab, UI_HIT, 1)) { L.pick = i; L.rules = 0; L.players = 0; }
            gx_text(g->name, cx + 12 * s, cy + 20 * s, 15 * s, 600, UI_INK, 1, GX_LEFT);
            gx_text(sub, cx + 12 * s, cy + 40 * s, 12.5f * s, 400, UI_MUTED, 1, GX_LEFT);
        } else {
            /* a game Play has no board for yet */
            char lab[80];
            float bx;
            s_fmt(lab, sizeof lab, "%s, not in Play", g->name);
            if (ui_button_off(ui_id("game", i), cx, cy, gw, gh, lab, 0, APP_NOT_HERE)) app_not_here(g->name);
            ui_clip(cx, cy, gw - 4 * s, gh);
            gx_text(g->name, cx + 12 * s, cy + 20 * s, 15 * s, 600, UI_INK, 0.55f, GX_LEFT);
            bx = cx + 12 * s + gx_text(sub, cx + 12 * s, cy + 40 * s, 12.5f * s, 400, UI_MUTED, 0.55f, GX_LEFT) + 6 * s;
            badge("Not in Play", bx, cy + 40 * s, 0x30373f, 0xd9dee4);
            ui_unclip();
        }
    }
    top += ((n + per - 1) / per) * (gh + 8 * s) + 6 * s;
    if (n) {
        base = &A.gam[idx[L.pick]];
        for (i = 0; i < A.ngam && k < 8; i++) if (s_eq(A.gam[i].key, base->key)) rules[k++] = &A.gam[i];
        if (k > 1) {
            const char *names[8];
            static char rn[8][24];
            for (i = 0; i < k; i++) { s_cpy(rn[i], rules[i]->rules, 24); rn[i][0] = s_upper(rn[i][0]); names[i] = rn[i]; }
            gx_text("Rules", ix, top + 10 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
            top += 22 * s;
            top += choices(1, names, k, &L.rules, ix, top, iw) + 10 * s;
        }
        if (base->max > base->min) {
            const char *names[8];
            static char pn[8][4];
            int m = base->max - base->min + 1;
            for (i = 0; i < m && i < 8; i++) { s_fmt(pn[i], 4, "%d", base->min + i); names[i] = pn[i]; }
            gx_text("Players", ix, top + 10 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
            top += 22 * s;
            top += choices(2, names, m < 8 ? m : 8, &L.players, ix, top, iw) + 10 * s;
        }
        gx_text("Time per turn", ix, top + 10 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
        top += 22 * s;
        top += choices(3, TURN_NAME, 6, &L.turn, ix, top, iw) + 10 * s;
        if (ui_check(ui_id("new", 1), ix, top, 260 * s, "Private (by invitation)", L.priv)) L.priv = !L.priv;
        if (iw > 520 * s) { if (ui_check(ui_id("new", 2), ix + 270 * s, top, 200 * s, "Play the bot", !L.nobot)) L.nobot = !L.nobot; top += 40 * s; }
        else { top += 38 * s; if (ui_check(ui_id("new", 2), ix, top, 200 * s, "Play the bot", !L.nobot)) L.nobot = !L.nobot; top += 40 * s; }
        top += 6 * s;
        if (ui_button(ui_id("new", 3), ix, top, 200 * s, 44 * s, L.busy ? "Starting" TX_ELLIPSIS : "Start the table", UI_PRIMARY, !L.busy && game_for(base->key))) start_table();
        top += 44 * s;
    }
    if (L.msg[0]) top += 8 * s + ui_para(L.msg, ix, top + 8 * s, iw, 15 * s, 400, UI_DANGER, 1);
    return card_end(id, top) - y;
}

static float side_cards(float x, float y, float w) {
    float s = ui_scale(), y0 = y, top, iw = w - 36 * s, ix = x + 18 * s;
    int i, id;
    if (L.ninv) {
        id = ui_id("card", 3);
        top = card_begin(id, x, y, w, "Invitations for you", 0);
        for (i = 0; i < L.ninv; i++) {
            char t[64];
            ui_seg seg[2];
            if (i) gx_fill(ix, top, iw, 1 * s, 0x2a3139, 1, 0);
            s_fmt(t, sizeof t, "%s #%s from ", app_game_name(L.inv[i].key), L.inv[i].id);
            seg[0].text = t; seg[0].link = 0; seg[0].color = 0; seg[0].weight = 400;
            seg[1].text = L.inv[i].from; seg[1].link = APP_LINK(L.inv[i].from); seg[1].color = 0; seg[1].weight = 600;
            top += 6 * s + app_rich(seg, 2, ix, top + 6 * s, iw, 14.5f * s, 1);
            if (!game_for(L.inv[i].key)) {
                if (ui_button_off(ui_id("ivjoin", i), ix, top + 4 * s, 90 * s, 38 * s, "Join", 1, APP_NOT_HERE)) app_not_here(app_game_name(L.inv[i].key));
            } else if (ui_button(ui_id("ivjoin", i), ix, top + 4 * s, 90 * s, 38 * s, "Join", UI_PRIMARY, 1)) join(L.inv[i].id);
            if (ui_button(ui_id("ivno", i), ix + 98 * s, top + 4 * s, 100 * s, 38 * s, "Decline", UI_PLAIN, 1)) {
                char line[40];
                s_fmt(line, sizeof line, "UNV %s %s", L.inv[i].id, A.me);
                app_send(line);
                ask_lobby();
            }
            top += 50 * s;
        }
        y = card_end(id, top) + 14 * s;
    }
    id = ui_id("card", 4);
    top = card_begin(id, x, y, w, "Online now", 0);
    if (!L.nwho) top += ui_para("Nobody else is online.", ix, top, iw, 14.5f * s, 400, UI_MUTED, 1);
    for (i = 0; i < L.nwho; i++) {
        ui_seg seg[2];
        float ly = top + 6 * s;
        if (i) gx_fill(ix, top, iw, 1 * s, 0x2a3139, 1, 0);
        gx_fill(ix, ly + 6 * s, 8 * s, 8 * s, L.who[i].idle > 600 ? 0x6a737e : UI_OK, 1, 4 * s);
        seg[0].text = L.who[i].name; seg[0].link = APP_LINK(L.who[i].name); seg[0].color = 0; seg[0].weight = 600;
        seg[1].text = s_ieq(L.who[i].name, A.me) ? " (you)" : L.who[i].bot ? " (the bot)" : ""; seg[1].link = 0; seg[1].color = UI_MUTED; seg[1].weight = 400;
        top = ly + app_rich(seg, 2, ix + 16 * s, ly - 2 * s, iw - 16 * s, 14.5f * s, 1) + 2 * s;
    }
    y = card_end(id, top) + 14 * s;
    if (!L.feed_none) {
        id = ui_id("card", 5);
        top = card_begin(id, x, y, w, "Recent turns", 0);
        if (ui_link(ui_id("lob", 1), x + w - 18 * s - gx_measure("All activity", 13 * s, 600), y + 29 * s, "All activity", 13 * s)) app_go("#/activity");
        top += feed_list(ix, top - 6 * s, iw, 5, 13.5f * s, 1);
        y = card_end(id, top) + 14 * s;
    }
    if (!L.top_none && L.top_at) {
        id = ui_id("card", 6);
        top = card_begin(id, x, y, w, "Leaderboard", 0);
        if (ui_link(ui_id("lob", 2), x + w - 18 * s - gx_measure("Full leaderboard", 13 * s, 600), y + 29 * s, "Full leaderboard", 13 * s)) app_go("#/scores");
        if (!L.ntop) top += ui_para("Nobody has a score.", ix, top, iw, 14.5f * s, 400, UI_MUTED, 1);
        for (i = 0; i < L.ntop && i < 5; i++) {
            char r[16], p[24];
            ui_seg seg[2];
            if (i) gx_fill(ix, top, iw, 1 * s, 0x2a3139, 1, 0);
            s_fmt(r, sizeof r, "%d. ", L.top[i].rank);
            seg[0].text = r; seg[0].link = 0; seg[0].color = 0; seg[0].weight = 400;
            seg[1].text = L.top[i].name; seg[1].link = APP_LINK(L.top[i].name); seg[1].color = 0; seg[1].weight = 600;
            app_rich(seg, 2, ix, top + 5 * s, iw - 90 * s, 14 * s, 1);
            s_fmt(p, sizeof p, L.top[i].points == 1 ? "%d point" : "%d points", L.top[i].points);
            gx_text(p, ix + iw, top + 5 * s + 14 * s * 0.7f, 13 * s, 400, UI_MUTED, 1, GX_RIGHT);
            top += 30 * s;
        }
        top += 6 * s + ui_para("Anyone can get a score on a public server. The leaderboard is meant for conferences, festivals and LAN parties.", ix, top + 6 * s, iw, 13 * s, 400, UI_MUTED, 1);
        y = card_end(id, top) + 14 * s;
    }
    if (A.classic[0]) {
        ui_seg seg[3];
        int pressed = -1;
        id = ui_id("card", 7);
        top = card_begin(id, x, y, w, "Elsewhere", 0);
        seg[0].text = "Telnet, the classic web pages and period game programs reach the same tables. The "; seg[0].link = 0; seg[0].color = 0; seg[0].weight = 400;
        seg[1].text = "Welcome page"; seg[1].link = ui_id("lob", 3); seg[1].color = UI_ACCENT2; seg[1].weight = 400;
        seg[2].text = " shows how to play from each kind of computer."; seg[2].link = 0; seg[2].color = 0; seg[2].weight = 400;
        top += ui_rich(seg, 3, ix, top, iw, 13.5f * s, 1, &pressed);
        if (pressed == 1) { char u[200]; s_fmt(u, sizeof u, "%swelcome.htm", A.classic); pf_open_url(u); }
        y = card_end(id, top) + 14 * s;
    }
    return y - y0;
}

static float content_h[3];
static void lobby_page(app_area a) {
    float s = ui_scale(), pad = (A.narrow ? 12 : 18) * s, maxw = 1480 * s, w = a.w - 2 * pad, x, y, off, side = 340 * s, h1, h2;
    int sid = ui_id("scroll", SC_LOBBY);
    if (w > maxw) w = maxw;
    x = a.x + (a.w - w) / 2;
    off = ui_scroll_begin(sid, a.x, a.y, a.w, a.h, content_h[0]);
    y = a.y + pad + off;
    if (A.narrow) {
        h1 = tables_card(x, y, w);
        h1 += 14 * s + new_card(x, y + h1 + 14 * s, w);
        h2 = side_cards(x, y + h1 + 14 * s, w);
        content_h[0] = h1 + 14 * s + h2 + 2 * pad;
    } else {
        if (w * 0.27f > side) side = w * 0.27f > 360 * s ? 360 * s : w * 0.27f;
        if (side < 280 * s) side = 280 * s;
        h1 = tables_card(x, y, w - side - 16 * s);
        h1 += 14 * s + new_card(x, y + h1 + 14 * s, w - side - 16 * s);
        h2 = side_cards(x + w - side, y, side);
        content_h[0] = (h1 > h2 ? h1 : h2) + 2 * pad;
    }
    ui_scroll_end();
}

/* ---- the activity and the leaderboard ------------------------------------------------------------------------- */
static void page_head(float x, float y, const char *title, const char *note) {
    float s = ui_scale();
    gx_text(title, x + 18 * s, y + 30 * s, 26 * s, 600 | TX_SERIF, UI_INK, 1, GX_LEFT);
    (void)note;
}

static void activity_page(app_area a) {
    float s = ui_scale(), pad = (A.narrow ? 12 : 18) * s, w = a.w - 2 * pad, x, y, off, top, iw, ix;
    int id = ui_id("card", 20);
    if (w > 920 * s) w = 920 * s;
    x = a.x + (a.w - w) / 2; ix = x + 18 * s; iw = w - 36 * s;
    off = ui_scroll_begin(ui_id("scroll", SC_ACTIVITY), a.x, a.y, a.w, a.h, content_h[1]);
    y = a.y + pad + off;
    top = card_begin(id, x, y, w, 0, 0);
    page_head(x, y, "Activity", 0);
    top = y + 62 * s;
    top += ui_para("These are the latest turns at public tables, newest first. Each player's program reports its own name and machine.", ix, top, iw, 13.5f * s, 400, UI_MUTED, 1) + 8 * s;
    top += feed_list(ix, top, iw, 30, 15 * s, 0) + 12 * s;
    if (ui_button(ui_id("act", 1), ix, top, 110 * s, 40 * s, "Refresh", UI_PLAIN, 1)) ask_feed();
    if (ui_link(ui_id("act", 2), ix + iw - gx_measure("Back to the lobby", 15 * s, 600), top + 20 * s, "Back to the lobby", 15 * s)) app_go("#/lobby");
    top += 40 * s;
    content_h[1] = card_end(id, top) - y + 2 * pad;
    ui_scroll_end();
}

static void scores_page(app_area a) {
    float s = ui_scale(), pad = (A.narrow ? 12 : 18) * s, w = a.w - 2 * pad, x, y, off, top, iw, ix, col[7];
    int id = ui_id("card", 21), i, idx[APP_GAMES], n = distinct(idx), pick;
    const char *names[APP_GAMES + 1];
    static const char *HEAD[7] = {"Rank", "Player", "Points", "Wins", "Draws", "Losses", "Resigned"};
    char note[48];
    if (w > 920 * s) w = 920 * s;
    x = a.x + (a.w - w) / 2; ix = x + 18 * s; iw = w - 36 * s;
    off = ui_scroll_begin(ui_id("scroll", SC_SCORES), a.x, a.y, a.w, a.h, content_h[2]);
    y = a.y + pad + off;
    top = card_begin(id, x, y, w, 0, 0);
    page_head(x, y, "Leaderboard", 0);
    if (!L.top_none && L.top_at) { s_fmt(note, sizeof note, "%d players with a score", L.top_count); gx_text(note, x + w - 18 * s, y + 32 * s, 13 * s, 400, UI_MUTED, 1, GX_RIGHT); }
    top = y + 62 * s;
    top += ui_para("Every finished game scores points, including games against the bot. By default a win scores 4, a draw 2 and a loss 1. Resigning or running out of time scores 0.", ix, top, iw, 13.5f * s, 400, UI_MUTED, 1) + 10 * s;
    names[0] = "All games";
    for (i = 0; i < n; i++) names[i + 1] = A.gam[idx[i]].name;
    pick = 0;
    for (i = 0; i < n; i++) if (L.score_game == idx[i] + 1) pick = i + 1;
    {
        int was = pick;
        top += choices(4, names, n + 1, &pick, ix, top, iw) + 12 * s;
        if (pick != was) { L.score_game = pick ? idx[pick - 1] + 1 : 0; ask_top(); }
    }
    /* the table: the name takes what the numbers leave */
    {
        float nw = iw < 520 * s ? 52 * s : 76 * s;
        col[0] = ix; col[1] = ix + 54 * s;
        for (i = 2; i < 7; i++) col[i] = ix + iw - (7 - i) * nw;
        for (i = 0; i < 7; i++) {
            float cx = i == 1 ? col[1] : i == 0 ? col[0] + 40 * s : col[i] + nw - 8 * s;
            gx_text(HEAD[i], cx, top + 12 * s, 12.5f * s, 600, UI_MUTED, 1, i == 1 ? GX_LEFT : GX_RIGHT);
        }
        top += 26 * s;
        gx_fill(ix, top, iw, 1 * s, 0x2a3139, 1, 0);
        if (L.top_none) top += 8 * s + ui_para("This server shows no leaderboard.", ix, top + 8 * s, iw, 15 * s, 400, UI_MUTED, 1);
        else if (L.top_at && !L.ntop) top += 8 * s + ui_para("Nobody has a score. Finish a game to get one.", ix, top + 8 * s, iw, 15 * s, 400, UI_MUTED, 1);
        for (i = 0; i < L.ntop; i++) {
            lst_score *t = &L.top[i];
            int v[7], k;
            unsigned ink = i == 0 ? UI_ACCENT2 : UI_INK;
            float cy = top + 18 * s;
            v[0] = t->rank; v[2] = t->points; v[3] = t->wins; v[4] = t->draws; v[5] = t->losses; v[6] = t->resigns;
            for (k = 0; k < 7; k++) {
                char num[16];
                if (k == 1) {
                    ui_seg seg[1];
                    seg[0].text = t->name; seg[0].link = APP_LINK(t->name); seg[0].color = ink; seg[0].weight = 600;
                    ui_clip(col[1], top, col[2] - col[1], 36 * s);
                    app_rich(seg, 1, col[1], cy - 15 * s * 0.7f, col[2] - col[1], 15 * s, 1);
                    ui_unclip();
                    continue;
                }
                s_fmt(num, sizeof num, "%d", v[k]);
                gx_text(num, k == 0 ? col[0] + 40 * s : col[k] + nw - 8 * s, cy, 15 * s, 400, ink, 1, GX_RIGHT);
            }
            top += 36 * s;
            gx_fill(ix, top, iw, 1 * s, 0x2a3139, 1, 0);
        }
    }
    top += 14 * s;
    gx_fill(ix, top, 3 * s, 38 * s, UI_ACCENT, 1, 0);
    top += ui_para("Anyone can get a score on a public server. The leaderboard is meant for conferences, festivals and LAN parties.", ix + 12 * s, top, iw - 12 * s, 14 * s, 400, UI_MUTED, 1) + 14 * s;
    if (ui_button(ui_id("sco", 1), ix, top, 110 * s, 40 * s, "Refresh", UI_PLAIN, 1)) ask_top();
    if (ui_link(ui_id("sco", 2), ix + iw - gx_measure("Back to the lobby", 15 * s, 600), top + 20 * s, "Back to the lobby", 15 * s)) app_go("#/lobby");
    top += 40 * s;
    content_h[2] = card_end(id, top) - y + 2 * pad;
    ui_scroll_end();
}

void lobby_draw(app_area a) {
    float top;
    if (A.screen == SC_LOBBY) top = app_bar("Lobby", 0, 0);
    else if (A.screen == SC_ACTIVITY) top = app_bar("Lobby", "#/lobby", "Activity");
    else top = app_bar("Lobby", "#/lobby", "Leaderboard");
    a.y = top; a.h -= top;
    if (A.screen == SC_LOBBY) lobby_page(a);
    else if (A.screen == SC_ACTIVITY) activity_page(a);
    else scores_page(a);
}
