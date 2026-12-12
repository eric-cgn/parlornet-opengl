/* ParlorNet Play's core: the program around the games, and the entry points the platform calls. See app.h.
 *
 * On each new connection Play says which program and machine it is (IDENTIFY), asks for the message of the day
 * (GET motd) and, where the platform keeps a session, resumes it (SESSION). After signing in it reads the games the
 * server hosts (GAMES), the account's settings (PREFS) and the server's clock (TIME), and opens the screen the
 * address names. */
#include <string.h>
#include "platform.h"
#include "pn_gl.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"
#include "pal.h"
#include "testscene.h"

app_t A;
static int slow_up, slow_shown, slow_never, slow_dont;     /* the window about a slow computer (slow_watch) */

static int greeted;             /* the greeting of this connection was handled */
static int quiet;               /* the connection is being closed to start again: no word of it */
static int conn_gen;            /* counts connections, so a late reply of an old one is dropped */
static char status_text[120];

/* ---- small things every screen uses ---------------------------------------------------------------------------- */
void app_send(const char *line) { pn_req(line, 0, 0); }

void app_plain(char *s, int size) {
    static const char *WORD[][2] = {{"END", "Done"}, {"UND", "Undo"}};
    int k;
    for (k = 0; k < 2; k++) {
        int n = (int)strlen(WORD[k][0]), i;
        for (i = 0; s[i]; i++) {
            char before = i ? s[i - 1] : ' ', after = s[i + n];
            if (strncmp(s + i, WORD[k][0], (size_t)n) || (before >= 'A' && before <= 'Z') || (after >= 'A' && after <= 'Z')) continue;
            {
                char rest[256];
                s_cpy(rest, s + i + n, sizeof rest);
                s[i] = 0;
                s_cat(s, WORD[k][1], size);
                s_cat(s, rest, size);
            }
        }
    }
}

const app_game *app_game_of(const char *key) {
    int i;
    for (i = 0; i < A.ngam; i++) if (s_eq(A.gam[i].key, key)) return &A.gam[i];
    return 0;
}
const char *app_game_name(const char *key) {
    const app_game *g = app_game_of(key);
    static char name[40];
    int i;
    if (g) return g->name;
    for (i = 0; key[i] && key[i] != '/' && i < 39; i++) name[i] = key[i];
    name[i] = 0;
    return name;
}

/* the game of each table the program has listed, since a turn record names a table and no game */
static struct { char id[12], key[24]; } seen[96];
static int seen_next;
void app_remember_game(const char *id, const char *key) {
    int i;
    for (i = 0; i < 96; i++) if (s_eq(seen[i].id, id)) { s_cpy(seen[i].key, key, sizeof seen[i].key); return; }
    s_cpy(seen[seen_next].id, id, sizeof seen[0].id);
    s_cpy(seen[seen_next].key, key, sizeof seen[0].key);
    seen_next = (seen_next + 1) % 96;
}
const char *app_game_of_table(const char *id) {
    int i;
    for (i = 0; i < 96; i++) if (seen[i].id[0] && s_eq(seen[i].id, id)) return seen[i].key;
    return "";
}

void app_sound(int which) { if (A.sound) pf_sound(which); }
int app_motion(void) { return !A.less_motion; }

int app_link_hash(const char *name) {
    int h = 7;
    while (*name) h = h * 31 + s_lower(*name++);
    return h & 0x3fffffff;
}

/* ---- the server's clock and times in words ---------------------------------------------------------------------- */
/* days since 1970-01-01 of a date, for the time in TIME and in the turn records */
static long days_of(long y, long m, long d) {
    long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static double iso_secs(const char *t) {
    if (strlen(t) < 19 || t[4] != '-' || t[10] != 'T') return 0;
    return (double)days_of(s_num(t), s_num(t + 5), s_num(t + 8)) * 86400 + s_num(t + 11) * 3600 + s_num(t + 14) * 60 + s_num(t + 17);
}
static long srv_year;
double app_now(void) { return A.srv_secs ? A.srv_secs + (pf_now_ms() - A.srv_at) / 1000 : 0; }

void app_ago(const char *iso, char *out, int size) {
    static const char *MON[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    double t = iso_secs(iso), now = app_now(), s = now - t;
    out[0] = 0;
    if (!t) return;
    if (now && s < 60) s_cpy(out, "just now", size);
    else if (now && s < 3600) s_fmt(out, size, "%d min ago", (int)(s / 60));
    else if (now && s < 86400) s_fmt(out, size, "%d h ago", (int)(s / 3600));
    else if (now && s < 7 * 86400) s_fmt(out, size, "%d d ago", (int)(s / 86400));
    else {
        int m = (int)s_num(iso + 5);
        if (m < 1 || m > 12) return;
        if (s_num(iso) == srv_year) s_fmt(out, size, "%s %d", MON[m - 1], (int)s_num(iso + 8));
        else s_fmt(out, size, "%s %d, %d", MON[m - 1], (int)s_num(iso + 8), (int)s_num(iso));
    }
}

void app_secs(long s, char *out, int size) {
    if (s < 0) s = 0;
    if (s >= 86400) s_fmt(out, size, "%dd %dh", (int)(s / 86400), (int)(s % 86400 / 3600));
    else if (s >= 3600) s_fmt(out, size, "%dh %dm", (int)(s / 3600), (int)(s % 3600 / 60));
    else s_fmt(out, size, "%d:%c%c", (int)(s / 60), '0' + (int)(s % 60 / 10), '0' + (int)(s % 10));
}

/* ---- the address of each screen ------------------------------------------------------------------------------ */
static char route_now[64];

void app_mark(const char *route, int replace) {
    s_cpy(route_now, route, sizeof route_now);
    if (pf_has(PF_ROUTE)) pf_route_set(route, replace);
}

static int valid_name(const char *n) {
    int i;
    for (i = 0; n[i]; i++) {
        char c = n[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return i >= 1 && i <= 12;
}

/* opens the screen route names */
static void apply_route(const char *r) {
    if (!A.me[0]) return;
    if (s_starts(r, "#/table/") && s_isnum(r + 8)) { lobby_close(); table_open(r + 8); return; }
    table_close();
    if (s_eq(r, "#/activity")) lobby_open(SC_ACTIVITY);
    else if (s_eq(r, "#/scores")) lobby_open(SC_SCORES);
    else {
        lobby_open(SC_LOBBY);
        if (s_starts(r, "#/player/") && valid_name(r + 9)) profile_open(r + 9, 0);
    }
}

void app_go(const char *route) {
    app_mark(route, 0);
    apply_route(route);
    pf_redraw();
}

void pn_route(void) {
    char r[64];
    if (!pf_has(PF_ROUTE)) return;
    pf_route_get(r, sizeof r);
    s_cpy(route_now, r, sizeof route_now);
    apply_route(r);
    pf_redraw();
}

/* ---- connecting and the session ------------------------------------------------------------------------------- */
static void connect_now(void) {
    A.screen = SC_CONNECT;
    A.retry = 0;
    greeted = 0;
    conn_gen++;
    s_cpy(status_text, A.lost ? "The connection was lost. Reconnecting" TX_ELLIPSIS : "Connecting to the game server" TX_ELLIPSIS, sizeof status_text);
    pn_proto_reset();
    pf_conn_open();
    pf_label("ParlorNet Play. Connecting.");
    pf_redraw();
}

static void parse_greeting(const char *g) {
    s_words w;
    int i;
    s_split(&w, g);
    s_cpy(A.server, s_word(&w, 1), sizeof A.server);
    A.auth_none = 0; A.signup_email = 0; A.chat_mode = APP_CHAT_OPEN; A.nphr = 0;
    s_cpy(A.cred_label, "Password", sizeof A.cred_label);
    for (i = 2; i < w.n; i++) {
        const char *k = w.w[i];
        if (s_starts(k, "AUTH=")) { A.auth_none = s_eq(k + 5, "none"); if (A.auth_none) A.cred_label[0] = 0; }
        else if (s_starts(k, "SIGNUP=")) A.signup_email = s_eq(k + 7, "email");
        else if (s_starts(k, "CHAT=")) { A.chat_mode = s_eq(k + 5, "preset") ? APP_CHAT_PRESET : s_eq(k + 5, "off") ? APP_CHAT_OFF : APP_CHAT_OPEN; }
        else if (s_starts(k, "LABEL=")) s_cpy(A.cred_label, k + 6, sizeof A.cred_label);
    }
}

/* CHATMODE: the chat mode, and in preset mode the numbered phrases */
static void on_chl(void *ctx, const pn_reply *r) {
    int i, mode = A.chat_mode, n = 0;
    (void)ctx;
    if (!pn_ok(r)) return;
    for (i = 0; i < r->n; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "CHATMODE")) continue;
        if (s_eq(s_word(&w, 1), "MODE")) mode = s_eq(s_word(&w, 2), "preset") ? APP_CHAT_PRESET : s_eq(s_word(&w, 2), "off") ? APP_CHAT_OFF : APP_CHAT_OPEN;
        else if (n < 40) {
            int k = (int)s_num(s_word(&w, 1));
            if (k == n + 1) { s_rest(&w, 2, A.phr[n], sizeof A.phr[n]); n++; }
        }
    }
    A.chat_mode = mode;
    A.nphr = mode == APP_CHAT_PRESET ? n : 0;
    pf_redraw();
}
void app_ask_chat(void) { pn_req("CHATMODE", on_chl, 0); }

/* the text of the reply's TEXT lines, with a line for each, and none blank at the ends */
static void lines_of(const pn_reply *r, char *out, int size) {
    int i, n;
    out[0] = 0;
    for (i = 0; i < r->n; i++) {
        char t[160];
        if (!pn_is(r->lines[i], "TEXT")) continue;
        pn_field(r->lines[i], 1, t, sizeof t);
        if (out[0] || i) s_cat(out, "\n", size);
        s_cat(out, t, size);
    }
    n = (int)strlen(out);
    while (n && (out[n - 1] == '\n' || out[n - 1] == ' ')) out[--n] = 0;
    while (out[0] == '\n') memmove(out, out + 1, strlen(out));
}

/* the message of the day opens by itself when it changed since this machine last closed it */
static unsigned text_hash(const char *t) {
    unsigned h = 0x811c9dc5u;
    while (*t) { h ^= (unsigned char)*t++; h *= 0x01000193u; }
    return h;
}
static void hash_text(unsigned h, char *out) {
    int i;
    for (i = 7; i >= 0; i--) { out[i] = "0123456789abcdef"[h & 15]; h >>= 4; }
    out[8] = 0;
}

static int motd_up;
void app_motd(void) { motd_up = 1; ui_scroll_to(ui_id("motd", 1), 0); ui_focus(0); pf_redraw(); }
static void motd_seen(void) {
    char h[12];
    motd_up = 0;
    if (!A.motd[0]) return;
    hash_text(text_hash(A.motd), h);
    pf_store_set("motd", h);
}

static void on_ses(void *ctx, const pn_reply *r) {
    int i;
    char who[16];
    if (UNGEN(ctx) != conn_gen) return;
    for (i = 0; i < r->n; i++) if (pn_is(r->lines[i], "HANDLE")) { char h[40]; pn_field(r->lines[i], 1, h, sizeof h); pf_session_keep(h); }
    if (pn_ok(r) && pn_field(r->final, 1, who, sizeof who) && who[0] && !s_eq(who, "-")) { app_signed_in(who); return; }
    if (pn_err_is(r->final, "NOKEY")) {
        char m[120];
        pf_session_forget();
        pn_err_text(r->final, m, sizeof m);
        signin_show(m, 0);
        return;
    }
    signin_show("", 0);
}

/* The message of the day, and then the session. SESSION waits for every reply before it, because the Play extension
 * answers it itself, at once, and its reply would pass theirs. */
static void on_motd(void *ctx, const pn_reply *r) {
    char h[12], kept[16];
    if (UNGEN(ctx) != conn_gen) return;
    if (pn_ok(r)) {
        lines_of(r, A.motd, sizeof A.motd);
        hash_text(text_hash(A.motd), h);
        if (A.motd[0] && (pf_store_get("motd", kept, sizeof kept) < 0 || !s_eq(kept, h)) && !app_modal_open()) app_motd();
    }
    if (pf_has(PF_SESSION)) pn_req("SESSION", on_ses, GEN(conn_gen));
    else if (!auth_try_key()) signin_show("", 0);
}

/* ---- the addresses of the parlor's pages ----------------------------------------------------------------------------
 * The platform may know them ("classic" and "terms", which the web gets from its page). A platform that does not asks the
 * server after the greeting with SERVICES: the line SERVICE TERMS gives the terms page, and the classic pages are at the
 * same place (its address without "terms.htm"), or at the HTTP service's port on the platform's "host". Where the server
 * gives nothing, the platform's "classic_fallback" and "terms_fallback" are used. Without PF_LINKS there are none. */
static void links_from_platform(void) {
    if (pf_param("classic", A.classic, sizeof A.classic) < 0) A.classic[0] = 0;
    if (pf_param("terms", A.terms, sizeof A.terms) < 0) A.terms[0] = 0;
    if (!pf_has(PF_LINKS)) { A.classic[0] = 0; A.terms[0] = 0; }
}

static int web_address(const char *s) { return s_starts(s, "http://") || s_starts(s, "https://"); }

static void on_services(void *ctx, const pn_reply *r) {
    int i, n;
    char key[16], port[16], addr[160], terms[160], http[16], host[160];
    if (UNGEN(ctx) != conn_gen) return;
    terms[0] = 0; http[0] = 0;
    if (pn_ok(r)) {
        for (i = 0; i < r->n; i++) {
            if (!pn_is(r->lines[i], "SERVICE")) continue;
            pn_field(r->lines[i], 1, key, sizeof key);
            pn_field(r->lines[i], 2, port, sizeof port);
            pn_field(r->lines[i], 3, addr, sizeof addr);
            if (s_eq(key, "TERMS")) s_cpy(terms, addr, sizeof terms);
            else if (s_eq(key, "HTTP")) s_cpy(http, port, sizeof http);
        }
    }
    n = (int)strlen(terms);
    if (!web_address(terms)) { terms[0] = 0; n = 0; }
    if (!A.terms[0] && terms[0]) s_cpy(A.terms, terms, sizeof A.terms);
    if (!A.classic[0]) {
        if (n > 9 && s_eq(terms + n - 9, "terms.htm")) { terms[n - 9] = 0; s_cpy(A.classic, terms, sizeof A.classic); }
        else if (s_num(http) > 0 && pf_param("host", host, sizeof host) > 0) s_fmt(A.classic, sizeof A.classic, "http://%s:%d/", host, (int)s_num(http));
    }
    if (!A.classic[0] && pf_param("classic_fallback", A.classic, sizeof A.classic) < 0) A.classic[0] = 0;
    if (!A.terms[0] && pf_param("terms_fallback", A.terms, sizeof A.terms) < 0) A.terms[0] = 0;
    pf_redraw();
}

static void on_greeting(void) {
    char prog[48], mach[48], line[128];
    greeted = 1;
    A.up = 1;
    parse_greeting(pn_proto_greeting());
    pf_client(prog, sizeof prog, mach, sizeof mach);
    s_fmt(line, sizeof line, "IDENTIFY\tPROGRAM\t%s", prog);
    app_send(line);
    if (mach[0]) { s_fmt(line, sizeof line, "IDENTIFY\tMACHINE\t%s", mach); app_send(line); }
    pn_req("GET\tmotd", on_motd, GEN(conn_gen));
    /* a new connection may be to another parlor, so the pages of the last one are forgotten */
    links_from_platform();
    if (pf_has(PF_LINKS) && !(A.classic[0] && A.terms[0])) pn_req("SERVICES", on_services, GEN(conn_gen));
}

/* ---- signed in ----------------------------------------------------------------------------------------------- */
static void on_gam(void *ctx, const pn_reply *r) {
    int i;
    if (UNGEN(ctx) != conn_gen) return;
    A.ngam = 0;
    for (i = 0; i < r->n && A.ngam < APP_GAMES; i++) {
        s_words w;
        app_game *g;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "GAME") || w.n < 4) continue;
        g = &A.gam[A.ngam++];
        s_cpy(g->key, w.w[1], sizeof g->key); s_cpy(g->rules, w.w[2], sizeof g->rules); s_cpy(g->name, w.w[3], sizeof g->name);
        g->min = (int)s_num(s_word(&w, 4)); g->max = (int)s_num(s_word(&w, 5));
        if (g->min < 1) g->min = 2;
        if (g->max < g->min) g->max = g->min;
        g->staged = strstr(s_word(&w, 6), "staged") != 0;
        g->nomoves = strstr(s_word(&w, 6), "nomoves") != 0;
    }
}

static void on_prf(void *ctx, const pn_reply *r) {
    int i;
    if (UNGEN(ctx) != conn_gen) return;
    for (i = 0; i < r->n; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "PREF")) continue;
        if (s_eq(s_word(&w, 1), "gwcolors")) pal_gw_set(s_word(&w, 2));
        else if (s_eq(s_word(&w, 1), "rtcolors")) pal_rt_set(s_word(&w, 2));
        else if (s_eq(s_word(&w, 1), "bghome")) A.bg_left = s_starts(s_word(&w, 2), "left");
    }
}

static void on_tim(void *ctx, const pn_reply *r) {
    int i;
    if (UNGEN(ctx) != conn_gen) return;
    for (i = 0; i < r->n; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (s_eq(s_word(&w, 0), "TIME") && iso_secs(s_word(&w, 2))) {
            A.srv_secs = iso_secs(w.w[2]); A.srv_at = pf_now_ms(); srv_year = s_num(w.w[2]);
        }
    }
}

/* the account's settings came: the screen the address names opens */
static void on_ready(void *ctx, const pn_reply *r) {
    char rt[64];
    (void)r;
    if (UNGEN(ctx) != conn_gen) return;
    rt[0] = 0;
    if (pf_has(PF_ROUTE)) pf_route_get(rt, sizeof rt);
    else s_cpy(rt, route_now, sizeof rt);
    if (!rt[0] || s_eq(rt, "#/") || s_eq(rt, "#")) { s_cpy(rt, "#/lobby", sizeof rt); app_mark(rt, 1); }
    s_cpy(route_now, rt, sizeof route_now);
    apply_route(rt);
    pf_redraw();
}

void app_signed_in(const char *name) {
    char m[64];
    s_cpy(A.me, name, sizeof A.me);
    s_fmt(m, sizeof m, "Signed in as %s", name);
    pf_say(m);
    pn_req("GAMES", on_gam, GEN(conn_gen));
    pn_req("PREFS\tGET\tgwcolors", on_prf, GEN(conn_gen));
    pn_req("PREFS\tGET\tbghome", on_prf, GEN(conn_gen));
    pn_req("PREFS\tGET\trtcolors", on_prf, GEN(conn_gen));
    pn_req("TIME", on_tim, GEN(conn_gen));
    pn_req("TIME", on_ready, GEN(conn_gen));
    if (pf_has(PF_PUSH)) pf_push_state();
}

static void on_out(void *ctx, const pn_reply *r) {
    (void)ctx; (void)r;
    if (pf_has(PF_SESSION)) pf_session_forget();
    app_mark("#/", 1);
    signin_show("Signed out.", 1);
}
static void out_now(void) {
    table_close();
    lobby_close();
    A.me[0] = 0;
    pn_req("SIGNOUT", on_out, 0);
}
static int out_pending;
void settings_push_off_done(void);
void app_sign_out(void) {
    /* a browser signed out gets no more notifications for the account: its subscription goes first, while the
     * session that may remove it is still good */
    if (pf_has(PF_PUSH)) { out_pending = 1; pf_push_off(); pf_timer(T_RETRY + 1, 3000); return; }
    out_now();
}
void settings_push_off_done(void) { if (out_pending) { out_pending = 0; out_now(); } }

/* ---- the platform's calls ------------------------------------------------------------------------------------ */
void pn_start(void) {
    char v[16];
    memset(&A, 0, sizeof A);
    A.sound = !(pf_store_get("sound", v, sizeof v) >= 0 && s_eq(v, "off"));
    A.auto_turn = !(pf_store_get("autoturn", v, sizeof v) >= 0 && s_eq(v, "off"));
    if (pf_store_get("motion", v, sizeof v) >= 0) A.less_motion = s_eq(v, "less");
    else A.less_motion = pf_param("motion", v, sizeof v) >= 0 && s_eq(v, "reduce");
    /* the graphics detail: what the player chose, else what the platform suggests, else high. The old step "extreme" is read as high. */
    A.detail = GX_HIGH;
    if (pf_store_get("detail", v, sizeof v) >= 0 && (s_eq(v, "low") || s_eq(v, "high") || s_eq(v, "extreme"))) A.detail = s_eq(v, "low") ? GX_LOW : GX_HIGH;
    else if (pf_param("detail", v, sizeof v) >= 0 && (s_eq(v, "low") || s_eq(v, "high"))) A.detail = s_eq(v, "low") ? GX_LOW : GX_HIGH;
    gx_set_detail(A.detail);
    /* large textures: what the player chose, else what the platform suggests, else off */
    A.large = 0;
    if (pf_store_get("large", v, sizeof v) >= 0 && (s_eq(v, "on") || s_eq(v, "off"))) A.large = s_eq(v, "on");
    else if (pf_param("large", v, sizeof v) >= 0 && s_eq(v, "on")) A.large = 1;
    gx_set_large(A.large);
    if (pf_store_get("slowmsg", v, sizeof v) >= 0 && s_eq(v, "off")) slow_never = 1;
    links_from_platform();
    A.stats = pf_param("stats", v, sizeof v) >= 0;
    pal_start();
    connect_now();
}

void pn_timer(int id) {
    if (id == T_RETRY && !A.up) connect_now();
    else if (id == T_RETRY + 1) settings_push_off_done();
    else if (id >= T_LOBBY && id < T_POLL) lobby_timer(id);
    else if (id >= T_POLL && id < T_POLL + 10) table_timer(id);
    pf_redraw();
}

void pn_conn_up(void) { pf_redraw(); }

void pn_conn_bytes(const char *bytes, int n) {
    pn_proto_feed(bytes, n);
    if (!greeted && pn_proto_greeting()) on_greeting();
    pf_redraw();
}

/* A readout the platform asked for (pn_readout), drawn last in the top right corner on a dark panel, a line at a time. */
static char readout[1024];
void pn_readout(const char *text) { s_cpy(readout, text, sizeof readout); }
static void draw_readout(float W, float s) {
    char line[160];
    const char *p = readout;
    float w = 0, h = 0, size = 11 * s, lh = 14 * s, x = 0, y;
    int pass;
    for (pass = 0; pass < 2; pass++) {
        const char *q = p;
        y = 4 * s + 6 * s;
        while (*q) {
            int n = 0;
            while (*q && *q != '\n' && n < (int)sizeof line - 1) line[n++] = *q++;
            line[n] = 0;
            if (*q == '\n') q++;
            if (pass == 0) {
                float m = gx_measure(line, size, 400);
                if (m > w) w = m;
                h += lh;
            } else {
                gx_text(line, x + 6 * s, y + 7 * s, size, 400, 0xffffff, 1, GX_LEFT);
                y += lh;
            }
        }
        if (pass == 0) {
            x = W - w - 12 * s - 6 * s;
            if (x < 0) x = 0;
            gx_fill(x, 4 * s, w + 12 * s, h + 12 * s, 0x000000, 0.78f, 4 * s);
        }
    }
}

void pn_conn_note(const char *text) {
    if (A.screen != SC_CONNECT) return;
    s_cpy(status_text, text, sizeof status_text);
    pf_label(status_text);
    pf_redraw();
}

void pn_conn_down(void) {
    int was = A.up || greeted;
    A.up = 0;
    pn_proto_closed();
    pf_cred_close();
    table_lost();
    if (quiet) { quiet = 0; A.lost = 0; greeted = 0; A.me[0] = 0; connect_now(); return; }
    if (was) {
        A.lost = 1;
        A.me[0] = 0;
        A.screen = SC_CONNECT;
        s_cpy(status_text, "The connection was lost. Reconnecting" TX_ELLIPSIS, sizeof status_text);
        pf_timer(T_RETRY, 1500);
    } else {
        A.screen = SC_CONNECT;
        A.retry = 1;
        s_cpy(status_text, "The game server isn't answering.", sizeof status_text);
    }
    greeted = 0;
    pf_redraw();
}

void app_reconnect(void) { quiet = 1; pf_conn_close(); }

void pn_resize(void) { pf_redraw(); }
void pn_visible(int shown) { A.hidden = !shown; if (shown) { lobby_visible(); pf_redraw(); } }
void pn_text(const char *value, int caret) { ui_text_input(value, caret); }
void pn_mirror(int id, int press) {
    if (press && A.screen == SC_TABLE) table_input();
    ui_mirror(id, press);
}
void pn_cred_submit(const char *name, const char *secret) { signin_cred(name, secret); pf_redraw(); }
void pn_cred_cancel(void) { signin_cred_cancel(); pf_redraw(); }
void pn_cred_stay(int on) { signin_stay(on); pf_redraw(); }
void pn_push_state(int state, const char *kinds) { settings_push_state(state, kinds); pf_redraw(); }
void pn_push_error(const char *text) { settings_push_error(text); pf_redraw(); }
void pn_fetched(int id, const char *body, int n) { pal_fetched(id, body, n); pf_redraw(); }

void pn_pointer(int kind, float x, float y, int id, int touch, int mods) {
    if (kind == PN_DOWN && A.screen == SC_TABLE) table_input();
    ui_pointer(kind, x, y, id, touch, mods);
    if (A.screen == SC_TABLE) table_pointer_any();
}
void pn_wheel(float x, float y, float dx, float dy, int mods) {
    if (A.screen == SC_TABLE && table_wheel(x, y, dx, dy, mods)) return;
    ui_wheel(x, y, dx, dy);
}

/* ---- windows over the screen: a question, the blank's letter, the message of the day ---------------------------- */
static struct { int up, danger; char title[64], text[200], yes[32]; app_answer_fn fn; } ask;
void app_confirm(const char *title, const char *text, const char *yes, int danger, app_answer_fn fn) {
    s_cpy(ask.title, title, sizeof ask.title); s_cpy(ask.text, text, sizeof ask.text); s_cpy(ask.yes, yes, sizeof ask.yes);
    ask.danger = danger; ask.fn = fn; ask.up = 1;
    ui_focus(0);
    pf_redraw();
}
static app_letter_fn letter_fn;
static int letter_up;
void app_ask_letter(app_letter_fn fn) { letter_fn = fn; letter_up = 1; pf_redraw(); }

static char soon_game[40];
static int soon_up;
void app_not_here(const char *game) { s_cpy(soon_game, game, sizeof soon_game); soon_up = 1; ui_focus(0); pf_redraw(); }
static void draw_soon(void) {
    float s = ui_scale(), h = ui_para(APP_NOT_HERE, 0, 0, 476 * s, 15 * s, 400, UI_INK, 0) + 150 * s, bw;
    int closed = 0;
    char title[64];
    ui_rect in;
    s_fmt(title, sizeof title, "%s is not in Play", soon_game);
    in = ui_modal_begin(ui_id("soon", 0), 520 * s, h, title, &closed);
    ui_para(APP_NOT_HERE, in.x, in.y, in.w, 15 * s, 400, UI_INK, 1);
    if (ui_button(ui_id("soon", 1), in.x + in.w - 100 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "OK", UI_PRIMARY, 1)) closed = 1;
    if (A.classic[0]) {
        bw = gx_measure("The ways to play", 15 * s, 600) + 32 * s;
        if (ui_button(ui_id("soon", 2), in.x + in.w - 110 * s - bw, in.y + in.h - 44 * s, bw, 44 * s, "The ways to play", UI_PLAIN, 1)) {
            char u[200];
            s_fmt(u, sizeof u, "%swelcome.htm", A.classic);
            pf_open_url(u);
        }
    }
    ui_modal_end();
    if (closed) { soon_up = 0; pf_redraw(); }
    else if (!ui_focused()) ui_focus(ui_id("soon", 1));
}

/* A slow computer: after several seconds of frames that take too long while something is moving, once, a window says so and
 * where to lower the detail. It changes nothing by itself, and says nothing at the lowest detail or to a player who asked not to be told. */
static int slow_up, slow_shown, slow_never, slow_dont;
static double slow_last, slow_acc;
static void slow_watch(void) {
    double now = pf_now_ms(), dt = now - slow_last;
    slow_last = now;
    if (A.detail == GX_LOW || slow_shown || slow_never || A.screen == SC_CONNECT) return;
    if (dt > 90 && dt < 500) slow_acc += dt;
    else if (dt >= 500) slow_acc = 0;
    else if (slow_acc > 0) slow_acc -= dt;
    if (slow_acc > 5000) { slow_up = 1; slow_shown = 1; ui_focus(0); pf_redraw(); }
}
/* for the tests: this session has not been told yet, and the player has not asked not to be */
void app_slow_forget(void) { slow_up = slow_shown = slow_never = slow_dont = 0; slow_acc = 0; }
static void draw_slow(void) {
    float s = ui_scale(), h = 200 * s;
    int closed = 0;
    ui_rect in;
    in = ui_modal_begin(ui_id("slow", 0), 480 * s, h, "Drawing slowly", &closed);
    ui_para("This computer is drawing slowly. You can lower Graphics detail in Settings.", in.x, in.y, in.w, 15 * s, 400, UI_INK, 1);
    if (ui_check(ui_id("slow", 1), in.x, in.y + 62 * s, 300 * s, "Don't show this again", slow_dont)) slow_dont = !slow_dont;
    if (ui_button(ui_id("slow", 2), in.x + in.w - 100 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "OK", UI_PRIMARY, 1)) closed = 1;
    if (ui_button(ui_id("slow", 3), in.x + in.w - 110 * s - 130 * s, in.y + in.h - 44 * s, 130 * s, 44 * s, "Settings", UI_PLAIN, 1)) { closed = 1; settings_open(); }
    ui_modal_end();
    if (closed) {
        slow_up = 0;
        if (slow_dont) { slow_never = 1; pf_store_set("slowmsg", "off"); }
        pf_redraw();
    } else if (!ui_focused()) ui_focus(ui_id("slow", 2));
}
int app_modal_open(void) { return slow_up || safety_is_open() || soon_up || motd_up || ask.up || letter_up || profile_is_open() || settings_is_open() || auth_is_open(); }

static void draw_confirm(void) {
    float s = ui_scale(), h, bw = 110 * s;
    int closed = 0, answer = -1;
    ui_rect in;
    h = ui_para(ask.text, 0, 0, 500 * s - 44 * s, 15 * s, 400, UI_INK, 0);
    in = ui_modal_begin(ui_id("ask", 0), 520 * s, h + 150 * s, ask.title, &closed);
    ui_para(ask.text, in.x, in.y, in.w, 15 * s, 400, UI_INK, 1);
    if (ui_button(ui_id("ask", 1), in.x + in.w - 2 * bw - 10 * s, in.y + in.h - 44 * s, bw, 44 * s, "No", UI_PLAIN, 1)) answer = 0;
    if (ui_button(ui_id("ask", 2), in.x + in.w - bw, in.y + in.h - 44 * s, bw, 44 * s, ask.yes, ask.danger ? UI_DANGER_B : UI_PRIMARY, 1)) answer = 1;
    ui_modal_end();
    if (closed) answer = 0;
    if (answer >= 0) { app_answer_fn fn = ask.fn; ask.up = 0; if (fn) fn(answer); pf_redraw(); }
    else if (!ui_focused()) ui_focus(ui_id("ask", 1));
}

static void draw_letter(void) {
    float s = ui_scale(), cell = 46 * s, gap = 6 * s;
    int closed = 0, i, per, chosen = 0;
    ui_rect in = ui_modal_begin(ui_id("letter", 0), 560 * s, 330 * s, "Which letter is the blank?", &closed);
    per = (int)((in.w + gap) / (cell + gap));
    if (per < 1) per = 1;
    for (i = 0; i < 26; i++) {
        char t[2];
        t[0] = (char)('A' + i); t[1] = 0;
        if (ui_button(ui_id("letter", 1 + i), in.x + (i % per) * (cell + gap), in.y + (i / per) * (cell + gap), cell, cell, t, UI_PLAIN, 1))
            chosen = 'A' + i;
    }
    if (ui_button(ui_id("letter", 40), in.x + in.w - 110 * s, in.y + in.h - 44 * s, 110 * s, 44 * s, "Cancel", UI_PLAIN, 1)) closed = 1;
    ui_modal_end();
    if (chosen || closed) { app_letter_fn fn = letter_fn; letter_up = 0; if (fn) fn((char)chosen); pf_redraw(); }
    else if (!ui_focused()) ui_focus(ui_id("letter", 1));
}

/* The message of the day, in a framed area of a fixed size that scrolls, in a fixed-pitch face: a line is never wrapped, so the
 * columns an operator laid out stay where they were. The server sends at most 73 characters to a line. On a screen too
 * narrow for 73 columns the text is made smaller to fit them, down to a limit, and then the area is cut at the right edge. The
 * wheel, a finger, the arrow keys, Page Up, Page Down, Home and End scroll it. Each address in it is a link. */
#define MOTD_COLS 73
#define MOTD_ROWS 20
static float motd_lh;
static void motd_metrics(float *size, float *lh, float *colw) {
    float s = ui_scale(), W = gx_w(), want = 13 * s, ratio = gx_measure("MMMMMMMMMM", 100, TX_MONO | 400) / 1000.0f, avail, sz;
    avail = (W < 120 * s ? 120 * s : W - 24 * s) - 44 * s - 26 * s;       /* the modal's room, less its padding and the frame's */
    sz = want;
    if (MOTD_COLS * ratio * sz > avail) sz = avail / (MOTD_COLS * ratio);
    if (sz < 6 * s) sz = 6 * s;
    *size = sz; *lh = sz * 1.4f; *colw = MOTD_COLS * ratio * sz;
}
static void draw_motd(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), size, lh, colw, w, th, top, y, off, fx;
    int closed = 0, k = 0, nl = 1, i;
    const char *text = A.motd[0] ? A.motd : "There is no message of the day.";
    char label[400];
    ui_rect in;
    motd_metrics(&size, &lh, &colw);
    motd_lh = lh;
    w = colw + 26 * s + 44 * s;
    if (w > W - 24 * s) w = W - 24 * s;
    for (i = 0; text[i]; i++) if (text[i] == '\n') nl++;
    th = MOTD_ROWS * lh;                                           /* a fixed size, whatever the length of the message */
    if (th > H - 230 * s) th = H - 230 * s;
    if (th < 3 * lh) th = 3 * lh;
    in = ui_modal_begin(ui_id("motd", 0), w, th + 160 * s, "Message of the day", &closed);
    {
        gx_box b;
        memset(&b, 0, sizeof b);
        b.color = 0x12161a; b.radius = 10 * s; b.line = 1 * s; b.edge = 0x2b333c;
        gx_rect(in.x, in.y, in.w, th + 24 * s, &b);
    }
    top = in.y + 12 * s;
    fx = in.x + (in.w - 14 * s - colw) / 2;                        /* the columns, in the middle of the frame when it is wider than they are */
    if (fx < in.x + 8 * s) fx = in.x + 8 * s;
    off = ui_scroll_begin(ui_id("motd", 1), in.x + 2 * s, top, in.w - 4 * s, th, nl * lh);
    {
        /* what a screen reader gets: the message with its runs of spaces and its line ends made single spaces */
        int o = 0, sp = 1;
        s_cpy(label, "Message of the day. ", sizeof label);
        o = (int)strlen(label);
        for (i = 0; text[i] && o < (int)sizeof label - 2; i++) {
            char c = text[i] == '\n' ? ' ' : text[i];
            if (c == ' ') { if (sp) continue; sp = 1; } else sp = 0;
            label[o++] = c;
        }
        label[o] = 0;
        ui_scroll_label(ui_id("motd", 1), label);
    }
    y = top + off;
    {
        const char *p = text;
        while (*p) {
            char line[160];
            int n = 0;
            while (p[n] && p[n] != '\n') { if (n < 159) line[n] = p[n]; n++; }
            line[n < 159 ? n : 159] = 0;
            if (!line[0] || y + lh < top - lh || y > top + th) y += lh;      /* a blank line, or one out of sight */
            else {
                /* each address in the line is a link */
                ui_seg seg[8];
                char parts[8][160];
                int ns = 0, at = 0, pressed = -1;
                while (line[at] && ns < 7) {
                    char *u = strstr(line + at, "http://"), *v = strstr(line + at, "https://");
                    int st, en;
                    if (!u || (v && v < u)) u = v;
                    if (!u) break;
                    st = (int)(u - line);
                    en = st;
                    while (line[en] && line[en] != ' ' && line[en] != '"' && line[en] != '<' && line[en] != '>') en++;
                    while (en > st && strchr(".,;:!?)", line[en - 1])) en--;
                    if (st > at) { memcpy(parts[ns], line + at, (size_t)(st - at)); parts[ns][st - at] = 0; seg[ns].text = parts[ns]; seg[ns].link = 0; ns++; }
                    memcpy(parts[ns], line + st, (size_t)(en - st)); parts[ns][en - st] = 0;
                    seg[ns].text = parts[ns]; seg[ns].link = A.classic[0] || pf_has(PF_LINKS) ? ui_id("motdlink", k++) : 0; ns++;
                    at = en;
                }
                if (line[at]) { s_cpy(parts[ns], line + at, sizeof parts[ns]); seg[ns].text = parts[ns]; seg[ns].link = 0; ns++; }
                for (i = 0; i < ns; i++) { seg[i].color = seg[i].link ? UI_ACCENT2 : 0; seg[i].weight = 400; }
                ui_mono(seg, ns, fx, y, size, 1, &pressed);
                if (pressed >= 0 && pf_has(PF_LINKS)) pf_open_url(seg[pressed].text);
                y += lh;
            }
            p += n;
            if (*p == '\n') p++;
        }
    }
    ui_scroll_end();
    if (ui_button(ui_id("motd", 2), in.x + in.w - 100 * s, in.y + th + 40 * s, 100 * s, 44 * s, "OK", UI_PRIMARY, 1)) closed = 1;
    ui_modal_end();
    if (closed) { motd_seen(); pf_redraw(); }
    else if (!ui_focused()) ui_focus(ui_id("motd", 2));
}

/* ---- the bar at the top ----------------------------------------------------------------------------------------- */
/* ---- the link to the plain web pages ---------------------------------------------------------------------------- */
/* The server's web site, which the server tells the program. It is the first thing the keyboard reaches and the
 * first thing a screen reader hears. show: drawn in a quiet style, or only in the focus order. */
static int plain_link(float x, float y, int show) {
    float s = ui_scale();
    if (!A.classic[0]) return 0;
    if (ui_link_quiet(ui_id("plain", 1), x, y, APP_PLAIN_LINK, 13 * s, show)) {
        char u[200];
        s_fmt(u, sizeof u, "%swelcome.htm", A.classic);
        pf_open_url(u);
        return 1;
    }
    return 0;
}

/* at a table, where there is no bar: the link is in the focus order, and shows itself while it has the focus */
static void plain_link_table_begin(void) { plain_link(10 * ui_scale(), 12 * ui_scale(), 0); }
static void plain_link_table_end(void) {
    float s = ui_scale(), w;
    if (!A.classic[0] || ui_focused() != ui_id("plain", 1)) return;
    w = gx_measure(APP_PLAIN_LINK, 13 * s, 400);
    gx_fill(4 * s, 0, w + 20 * s, 26 * s, 0x0c0e11, 0.96f, 8 * s);
    gx_text(APP_PLAIN_LINK, 14 * s, 13 * s, 13 * s, 400, UI_INK, 1, GX_LEFT);
}

float app_bar(const char *crumb, const char *crumb_route, const char *here) {
    float s = ui_scale(), W = gx_w(), h = APP_BAR * s, x, r, bs = 40 * s, extra = 0;
    float lw = A.classic[0] ? gx_measure(APP_PLAIN_LINK, 13 * s, 400) : 0;
    int strip = lw > 0 && (A.narrow || W < 1100 * s);       /* the link has a line of its own under the bar when the bar is tight */
    char t[64];
    if (strip) extra = 26 * s;
    gx_fill(0, 0, W, h + extra, 0x101317, 0.95f, 0);
    gx_fill(0, h + extra - 1 * s, W, 1 * s, 0x262c33, 1, 0);
    /* the link to the plain web pages comes first, so the keyboard and a screen reader reach it before anything else */
    if (lw > 0) {
        if (strip) plain_link(14 * s, h + extra / 2 - 1 * s, 1);
        else {
            float tl = W - 14 * s, sw = 0;
            if (A.me[0]) { tl -= gx_measure("Sign out", 15 * s, 600) + 20 * s + 6 * s; sw = gx_measure("Signed in as ", 15 * s, 400) + gx_measure(A.me, 15 * s, 700) + 18 * s; }
            tl -= bs + bs + 6 * s;
            if (A.me[0]) tl -= bs + 6 * s;
            plain_link(tl - sw - 20 * s - lw, h / 2, 1);
        }
    }
    /* the brand: a small board with four discs, and the name; it goes to the lobby */
    x = 14 * s;
    gx_icon(GX_I_BRAND, x, (h - 28 * s) / 2, 28 * s, 0xffffff, 1);
    {
        float tw = gx_text("ParlorNet", x + 36 * s, h / 2, 19 * s, 600 | TX_SERIF, UI_INK, 1, GX_LEFT);
        if (!A.narrow) gx_text("Play", x + 36 * s + tw + 6 * s, h / 2, 19 * s, 600 | TX_SERIF, UI_ACCENT, 1, GX_LEFT);
        if (A.me[0] && ui_button(ui_id("bar", 1), x - 4 * s, 6 * s, 36 * s + tw + (A.narrow ? 4 : 50) * s, h - 12 * s, "ParlorNet Play, the lobby", UI_HIT, 1))
            app_go("#/lobby");
        x += 36 * s + tw + (A.narrow ? 14 : 62) * s;
    }
    /* the tools at the right */
    r = W - 14 * s;
    if (A.me[0]) {
        float ow = gx_measure("Sign out", 15 * s, 600) + 20 * s;
        r -= ow;
        if (ui_button(ui_id("bar", 2), r, (h - bs) / 2, ow, bs, "Sign out", UI_QUIET, 1)) app_sign_out();
        r -= 6 * s;
    }
    r -= bs;
    if (ui_icon_button(ui_id("bar", 3), r, (h - bs) / 2, bs, GX_I_GEAR, "Settings", 0)) settings_open();
    r -= bs + 6 * s;
    if (ui_icon_button(ui_id("bar", 4), r, (h - bs) / 2, bs, GX_I_MOTD, "Message of the day", 0)) app_motd();
    if (A.me[0]) {
        r -= bs + 6 * s;
        if (ui_icon_button(ui_id("bar", 5), r, (h - bs) / 2, bs, GX_I_PULSE, "Activity: the latest turns", 0)) app_go("#/activity");
        if (!A.narrow) {
            ui_seg seg[2];
            float ww;
            seg[0].text = "Signed in as "; seg[0].link = 0; seg[0].color = UI_MUTED; seg[0].weight = 400;
            seg[1].text = A.me; seg[1].link = APP_LINK(A.me); seg[1].color = UI_INK; seg[1].weight = 700;
            ww = gx_measure("Signed in as ", 15 * s, 400) + gx_measure(A.me, 15 * s, 700) + 6 * s;
            if (r - ww - 12 * s > x + 120 * s) {
                r -= ww + 12 * s;
                app_rich(seg, 2, r, h / 2 - 15 * s * 0.7f, ww + 40 * s, 15 * s, 1);
            }
        }
    }
    /* where you are */
    if (!A.narrow && crumb) {
        float cx = x;
        ui_clip(x, 0, r - x - 10 * s, h);
        if (crumb_route) {
            if (ui_link(ui_id("bar", 6), cx, h / 2, crumb, 15 * s)) app_go(crumb_route);
            cx += gx_measure(crumb, 15 * s, 600);
            if (here) {
                s_fmt(t, sizeof t, "  /  %s", here);
                gx_text(t, cx, h / 2, 15 * s, 400, UI_MUTED, 1, GX_LEFT);
            }
        } else gx_text(crumb, cx, h / 2, 15 * s, 400, UI_MUTED, 1, GX_LEFT);
        ui_unclip();
    }
    return h + extra;
}

/* ---- cards -------------------------------------------------------------------------------------------------- */
#define CARDS 32
static struct { int id; float h; } cards[CARDS];
static struct { int id; float y, x, w; } card_open[4];
static int ncard_open;
static float card_h(int id) {
    int i;
    for (i = 0; i < CARDS; i++) if (cards[i].id == id) return cards[i].h;
    return 0;
}
float card_begin(int id, float x, float y, float w, const char *title, const char *note) {
    float s = ui_scale(), h = card_h(id);
    gx_box b;
    memset(&b, 0, sizeof b);
    b.color = 0x232930; b.radius = 12 * s; b.line = 1 * s; b.edge = 0x2f3740;
    if (h > 0) gx_rect(x, y, w, h, &b);
    if (ncard_open < 4) { card_open[ncard_open].id = id; card_open[ncard_open].y = y; card_open[ncard_open].x = x; card_open[ncard_open].w = w; ncard_open++; }
    if (title) {
        gx_text(title, x + 18 * s, y + 28 * s, 19 * s, 600 | TX_SERIF, UI_HEAD, 1, GX_LEFT);
        if (note) gx_text(note, x + w - 18 * s, y + 29 * s, 13 * s, 400, UI_MUTED, 1, GX_RIGHT);
        return y + 50 * s;
    }
    return y + 16 * s;
}
float card_end(int id, float y) {
    float s = ui_scale(), top = 0, h;
    int i, k = -1;
    if (ncard_open && card_open[ncard_open - 1].id == id) top = card_open[--ncard_open].y;
    h = y + 16 * s - top;
    for (i = 0; i < CARDS; i++) if (cards[i].id == id) { k = i; break; }
    if (k < 0) for (i = 0; i < CARDS; i++) if (!cards[i].id) { k = i; cards[i].id = id; break; }
    if (k < 0) k = 0;
    if (cards[k].h != h) { cards[k].h = h; pf_redraw(); }
    return top + h;
}

float app_rich(const ui_seg *segs, int n, float x, float y, float w, float size, int draw) {
    int pressed = -1;
    float h = ui_rich(segs, n, x, y, w, size, draw, &pressed);
    if (pressed >= 0 && segs[pressed].link) profile_open(segs[pressed].text, 0);
    return h;
}

/* ---- the frame ----------------------------------------------------------------------------------------------- */
static void draw_connect(app_area a) {
    float s = ui_scale(), w = a.w < 440 * s + 32 * s ? a.w - 32 * s : 440 * s, x = a.x + (a.w - w) / 2, y = a.y + a.h * 0.28f, top;
    top = card_begin(ui_id("card", 900), x, y, w, 0, 0);
    gx_text("ParlorNet Play", x + 18 * s, top + 18 * s, 30 * s, 600 | TX_SERIF, UI_INK, 1, GX_LEFT);
    top += 46 * s;
    top += ui_para(status_text, x + 18 * s, top, w - 36 * s, 16 * s, 400, UI_INK, 1);
    if (A.retry) {
        top += 10 * s;
        if (ui_button(ui_id("conn", 1), x + 18 * s, top, 130 * s, 42 * s, "Try again", UI_PLAIN, 1)) connect_now();
        top += 42 * s;
    }
    card_end(ui_id("card", 900), top);
    pf_label(status_text);
}

void pn_invalidate(void) { gx_invalidate(); pf_redraw(); }

int pn_stats(char *out, int size) {
    const gx_stats *g = gx_stats_last();
    s_fmt(out, size, "calls %d (text %d, rect %d, mesh %d), verts %d (%d lit), tris %d, fill %d px, %d textures, largest %dx%d, %d bytes, sheets %dp %dt, %d in use", (int)g->calls, g->text_calls, g->rect_calls, g->mesh_calls, (int)g->verts, (int)g->lit, (int)g->tris, (int)g->px, g->ntex, g->tex_w, g->tex_h, (int)g->tex_bytes, g->sheets_c, g->sheets_t, (int)g->sheet_used);
    return (int)strlen(out);
}

int pn_layout(char *out, int size) {
    out[0] = 0;
    if (A.screen == SC_TABLE) return table_layout(out, size);
    return ui_layout(out, size);
}

int pn_spots(char *out, int size) {
    int n;
    out[0] = 0;
    if (A.screen == SC_TABLE) table_spots(out, size);
    n = (int)strlen(out);
    return n + ui_scroll_spots(out + n, size - n);
}

void pn_frame(void) {
    float W, H, s;
    app_area a;
    if (pn_test) { test_scene_draw(pn_test); return; }
    slow_watch();
    gx_begin(UI_BG);
    ui_begin();
    auth_frame_begin();
    W = gx_w(); H = gx_h(); s = ui_scale();
    A.narrow = W <= 900 * s || W * 5 < H * 4;
    if (A.screen == SC_TABLE) { plain_link_table_begin(); table_draw(); plain_link_table_end(); }
    else {
        gx_glow(W, H);
        a.x = 0; a.w = W;
        if (A.screen == SC_CONNECT) { a.y = app_bar(0, 0, 0); a.h = H - a.y; draw_connect(a); }
        else if (A.screen == SC_SIGNIN) { a.y = app_bar("Sign in", 0, 0); a.h = H - a.y; signin_draw(a); }
        else { a.y = 0; a.h = H; lobby_draw(a); }
    }
    if (profile_is_open()) profile_draw();
    if (settings_is_open()) settings_draw();
    if (auth_is_open()) auth_draw();
    safety_draw();
    if (motd_up) draw_motd();
    if (letter_up) draw_letter();
    if (ask.up) draw_confirm();
    if (soon_up) draw_soon();
    if (slow_up) draw_slow();
    if (A.stats) {
        char t[200];
        pn_stats(t, sizeof t);
        gx_fill(4 * s, H - 22 * s, gx_measure(t, 12 * s, 400) + 12 * s, 20 * s, 0x000000, 0.7f, 4 * s);
        gx_text(t, 10 * s, H - 12 * s, 12 * s, 400, 0xffffff, 1, GX_LEFT);
        pf_redraw();
    }
    if (readout[0]) draw_readout(W, s);
    auth_frame_end();
    ui_end();
    gx_end();
}

int pn_key(int key, int mods, int intext) {
    if (A.screen == SC_TABLE) table_input();
    if (motd_up && !intext && ui_scroll_key(ui_id("motd", 1), key, motd_lh)) return 1;      /* the message of the day scrolls by the keys */
    if (ui_key(key, mods, intext)) return 1;
    if (app_modal_open()) return 0;
    if (A.screen == SC_SIGNIN) return signin_key(key, mods);
    if (A.screen == SC_TABLE) return table_key(key, mods, intext);
    return 0;
}
