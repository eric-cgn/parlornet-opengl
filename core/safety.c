/* ParlorNet Play's core: what keeps players safe and what tells them things. The report window (REPORT, with REPORTTEXT for a long
 * reason), the players a player ignores (IGNORE), the privacy options (PROFILE), and a window of text that scrolls, for
 * what is too long for a line, such as the server's terms or the answer to /ignored. They are in windows over
 * whatever is open, so a table stays open under them. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"

/* ---- the window of text that scrolls ------------------------------------------------------------------------------ */
#define TX_LINES 1200
static struct { int up, n; char title[64]; char buf[80000]; int at[TX_LINES]; float content; } X;
void app_text_open(const char *title) {
    X.up = 1; X.n = 0; X.at[0] = 0; X.content = 0;
    s_cpy(X.title, title, sizeof X.title);
    X.buf[0] = 0;
    pf_redraw();
}
void app_text_add(const char *line) {
    int used = X.n ? X.at[X.n - 1] + (int)strlen(X.buf + X.at[X.n - 1]) + 1 : 0, len = (int)strlen(line);
    if (X.n >= TX_LINES || used + len + 1 > (int)sizeof X.buf) return;
    memcpy(X.buf + used, line, (size_t)len + 1);
    X.at[X.n++] = used;
    pf_redraw();
}
int app_text_is_open(void) { return X.up; }
static void text_draw(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W < 624 * s ? W - 24 * s : 600 * s, y, off;
    int closed = 0, i;
    ui_rect in = ui_modal_begin(ui_id("text", 0), w, H - 48 * s, X.title, &closed);
    off = ui_scroll_begin(ui_id("text", 1), in.x, in.y, in.w, in.h - 56 * s, X.content);
    y = in.y + off;
    for (i = 0; i < X.n; i++) {
        const char *l = X.buf + X.at[i];
        y += l[0] ? ui_para(l, in.x, y, in.w - 12 * s, 15 * s, 400, UI_INK, 1) + 4 * s : 12 * s;
    }
    X.content = y - (in.y + off);
    ui_scroll_end();
    if (ui_button(ui_id("text", 2), in.x + in.w - 100 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "Close", UI_PRIMARY, 1)) closed = 1;
    ui_modal_end();
    if (closed) { X.up = 0; pf_redraw(); }
}

/* the terms and privacy statement, asked for as text (GET terms) and read in the window that scrolls */
static void on_terms(void *ctx, const pn_reply *r) {
    int i, any = 0;
    (void)ctx;
    if (!pn_ok(r)) { char m[160]; pn_err_text(r->final, m, sizeof m); ui_toast(m, 0); return; }
    for (i = 0; i < r->n; i++) if (pn_is(r->lines[i], "TEXT")) {
        char t[160];
        if (!any) { app_text_open("Terms and privacy"); any = 1; }
        pn_field(r->lines[i], 1, t, sizeof t);
        app_text_add(t);
    }
    if (!any) ui_toast("This server has no terms and privacy page.", 0);
}
void app_show_terms(void) { pn_req("GET\tterms", on_terms, 0); }

/* ---- ignoring ----------------------------------------------------------------------------------------------------- */
#define IGN_MAX 200
static char ign[IGN_MAX][16];
static int nign, ign_have;
static void on_ign_list(void *ctx, const pn_reply *r) {
    int i;
    (void)ctx;
    if (!pn_ok(r)) return;
    nign = 0;
    for (i = 0; i < r->n && nign < IGN_MAX; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (s_eq(s_word(&w, 0), "IGNORE") && w.n >= 2) s_cpy(ign[nign++], w.w[1], sizeof ign[0]);
    }
    ign_have = 1;
    pf_redraw();
}
void app_ignores_ask(void) { pn_req("IGNORE\tLIST", on_ign_list, 0); }
int app_ignored(const char *name) {
    int i;
    for (i = 0; i < nign; i++) if (s_ieq(ign[i], name)) return 1;
    return 0;
}
static void on_ign_set(void *ctx, const pn_reply *r) {
    (void)ctx;
    if (!pn_ok(r)) { char m[160]; pn_err_text(r->final, m, sizeof m); ui_toast(m, 0); }
    app_ignores_ask();
}
void app_ignore_set(const char *name, int on) {
    char l[48];
    s_fmt(l, sizeof l, "IGNORE\t%s\t%s", on ? "ADD" : "DELETE", name);
    pn_req(l, on_ign_set, 0);
}

/* ---- the privacy options ------------------------------------------------------------------------------------------ */
static int prv_known, prv_hidden, prv_have, prv_mail, prv_mail_listed;     /* prv_mail: invitation mail, on until the player turns it off; listed only while the server mails */
static void on_prv(void *ctx, const pn_reply *r) {
    int i;
    (void)ctx;
    if (!pn_ok(r)) return;
    prv_mail_listed = 0;
    for (i = 0; i < r->n; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "PROFILE") || w.n < 3) continue;
        if (s_eq(w.w[1], "invites.known")) prv_known = s_eq(w.w[2], "on");
        else if (s_eq(w.w[1], "stats.hidden")) prv_hidden = s_eq(w.w[2], "on");
        else if (s_eq(w.w[1], "mail.invites")) { prv_mail = s_eq(w.w[2], "on"); prv_mail_listed = 1; }
    }
    prv_have = 1;
    pf_redraw();
}
static void on_prv_set(void *ctx, const pn_reply *r) {
    (void)ctx;
    if (!pn_ok(r)) { char m[160]; pn_err_text(r->final, m, sizeof m); ui_toast(m, 0); }
    pn_req("PROFILE", on_prv, 0);
}
static void prv_set(const char *option, int on) {
    char l[48];
    s_fmt(l, sizeof l, "PROFILE\tSET\t%s\t%s", option, on ? "on" : "off");
    pn_req(l, on_prv_set, 0);
}

/* what Settings shows of them, asked for when Settings opens */
void safety_settings_ask(void) {
    pn_req("PROFILE", on_prv, 0);
    app_ignores_ask();
}
float safety_settings(float x, float y, float w, int draw) {
    float s = ui_scale(), y0 = y;
    int i;
    if (draw) {
        gx_fill(x, y, w, 1 * s, UI_LINE, 1, 0);
        gx_text("Privacy", x, y + 22 * s, 17 * s, 600 | TX_SERIF, UI_HEAD, 1, GX_LEFT);
    }
    y += 40 * s;
    y += ui_para("Your account keeps these choices. Nobody is told what you turn on.", x, y, w, 13.5f * s, 400, UI_MUTED, draw) + 6 * s;
    if (prv_have) {
        if (draw && ui_check(ui_id("prv", 1), x, y, w, "Accept invitations only from players I have played with", prv_known)) prv_set("invites.known", !prv_known);
        y += 40 * s;
        if (draw && ui_check(ui_id("prv", 2), x, y, w, "Hide my statistics from other players", prv_hidden)) prv_set("stats.hidden", !prv_hidden);
        y += 40 * s;
        if (prv_mail_listed) {
            /* the server mails invitations, so the player may turn that off */
            if (draw && ui_check(ui_id("prv", 3), x, y, w, "Email me when someone invites me to a table", prv_mail)) prv_set("mail.invites", !prv_mail);
            y += 36 * s;
            y += ui_para("The email goes to the address on your account, and only while you are not online. It names the player and the game, and it holds nothing they typed.", x, y, w, 13.5f * s, 400, UI_MUTED, draw) + 6 * s;
        }
    } else y += ui_para("This server has no privacy options.", x, y, w, 14 * s, 400, UI_MUTED, draw) + 6 * s;
    y += 10 * s;
    if (draw) {
        gx_fill(x, y, w, 1 * s, UI_LINE, 1, 0);
        gx_text("Ignored players", x, y + 22 * s, 17 * s, 600 | TX_SERIF, UI_HEAD, 1, GX_LEFT);
    }
    y += 40 * s;
    y += ui_para("An ignored player's chat is left out of what you see, and their invitations are turned down. They are not told.", x, y, w, 13.5f * s, 400, UI_MUTED, draw) + 6 * s;
    if (!nign) y += ui_para(ign_have ? "You are not ignoring anyone." : "Asking the server" TX_ELLIPSIS, x, y, w, 14.5f * s, 400, UI_INK, draw) + 6 * s;
    for (i = 0; i < nign; i++) {
        if (draw) {
            gx_text(ign[i], x + 4 * s, y + 18 * s, 15 * s, 600, UI_INK, 1, GX_LEFT);
            if (ui_button(ui_id("ign", i), x + w - 170 * s, y + 2 * s, 170 * s, 32 * s, "Stop ignoring", UI_PLAIN, 1)) app_ignore_set(ign[i], 0);
        }
        y += 38 * s;
    }
    return y - y0 + 8 * s;
}

/* ---- the report window -------------------------------------------------------------------------------------------- */
static struct { int up, busy, good; char tid[12]; ui_field_t who, why; char msg[120]; } R;
void app_report_open(const char *name, const char *tid) {
    memset(&R, 0, sizeof R);
    R.up = 1;
    s_cpy(R.tid, tid && tid[0] ? tid : "-", sizeof R.tid);
    R.who.max = 12;
    R.why.max = 150;
    if (name && name[0]) ui_field_set(&R.who, name);
    ui_focus(0);
    pf_redraw();
}
static void on_rpt(void *ctx, const pn_reply *r) {
    (void)ctx;
    R.busy = 0;
    R.good = pn_ok(r);
    if (R.good) { s_cpy(R.msg, "Your report was sent. Nobody else is told.", sizeof R.msg); ui_field_set(&R.why, ""); }
    else pn_err_text(r->final, R.msg, sizeof R.msg);
    pf_redraw();
}
static void send_report(void) {
    char why[UI_FIELD_MAX], who[16], clean[UI_FIELD_MAX], l[96];
    int n, at = 0, len, sent = 0;
    pn_clean(R.why.text, clean, sizeof clean);
    s_cpy(why, clean, sizeof why);
    pn_clean(R.who.text, clean, sizeof clean);
    s_cpy(who, clean, sizeof who);
    len = (int)strlen(why);
    while (len && why[len - 1] == ' ') why[--len] = 0;
    n = (int)strlen(who);
    while (n && who[n - 1] == ' ') who[--n] = 0;
    if (!why[0] && !who[0]) { s_cpy(R.msg, "Say who it is about, or what happened.", sizeof R.msg); R.good = 0; return; }
    /* a long reason goes first as lines of REPORTTEXT, each at most 67 characters, up to ten */
    while (why[at] && sent < 10) {
        int take = len - at > 67 ? 67 : len - at;
        char part[80];
        if (take == 67) { int k = take; while (k > 30 && why[at + k] != ' ') k--; if (k > 30) take = k; }
        memcpy(part, why + at, (size_t)take);
        part[take] = 0;
        at += take;
        while (why[at] == ' ') at++;
        s_fmt(l, sizeof l, "REPORTTEXT\t%s", part);
        pn_req(l, 0, 0);
        sent++;
    }
    if (who[0]) s_fmt(l, sizeof l, "REPORT\t%s\t%s", R.tid, who); else s_fmt(l, sizeof l, "REPORT\t%s", R.tid);
    R.busy = 1; R.msg[0] = 0;
    pn_req(l, on_rpt, 0);
}
static void report_draw(void) {
    float s = ui_scale(), W = gx_w(), w = W < 504 * s ? W - 24 * s : 480 * s, y, h;
    int closed = 0;
    ui_rect in;
    h = 360 * s;
    in = ui_modal_begin(ui_id("report", 0), w, h, "Report", &closed);
    y = in.y;
    y += ui_para("Tell the operator about a player or a problem. Neither the table nor the player is told.", in.x, y, in.w, 14.5f * s, 400, UI_INK, 1) + 10 * s;
    gx_text("The player, if it is about one", in.x, y + 8 * s, 13.5f * s, 400, UI_MUTED, 1, GX_LEFT);
    y += 20 * s;
    if (ui_field(ui_id("report", 1), in.x, y, in.w, 42 * s, &R.who, "Name", "The player this is about")) send_report();
    y += 50 * s;
    gx_text("What happened", in.x, y + 8 * s, 13.5f * s, 400, UI_MUTED, 1, GX_LEFT);
    y += 20 * s;
    if (ui_field(ui_id("report", 2), in.x, y, in.w, 42 * s, &R.why, "A few words", "What happened")) send_report();
    y += 50 * s;
    if (R.msg[0]) y += ui_para(R.msg, in.x, y, in.w, 14.5f * s, 400, R.good ? UI_OK : UI_DANGER, 1) + 4 * s;
    if (ui_button(ui_id("report", 3), in.x + in.w - 210 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "Cancel", UI_PLAIN, 1)) closed = 1;
    if (ui_button(ui_id("report", 4), in.x + in.w - 100 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "Send", UI_PRIMARY, !R.busy)) send_report();
    ui_modal_end();
    if (closed) { R.up = 0; ui_unfocus_field(); pf_redraw(); }
}
int app_report_is_open(void) { return R.up; }

/* ---- drawn with the rest ------------------------------------------------------------------------------------------ */
int safety_is_open(void) { return R.up || X.up; }
void safety_draw(void) {
    if (!X.up && !R.up) return;
    ui_raise();                 /* over whatever window was drawn before: a table's chat, Settings, the profile */
    if (R.up) report_draw();
    if (X.up) { ui_raise(); text_draw(); ui_lower(); }
    ui_lower();
}
