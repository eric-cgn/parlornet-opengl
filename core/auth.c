/* ParlorNet Play's core: signing in, making an account and changing the password (docs/accounts.md in the
 * server's repository). SIGNIN or REGISTER names the player, and the server asks its questions one at a time
 * (ASK), each answered with ANSWER. Each is shown as it comes: a password, an email address, the password the
 * server emailed, a new password, a yes or no. A password has 8 to 28 characters.
 *
 * Where the platform has a sign-in form of its own (PF_CREDENTIALS, the web), the name and the password are typed
 * into it, over the fields drawn here, so a password manager can fill them and offer to save them. Elsewhere the
 * fields are the core's own, and a password shows as dots.
 *
 * Stay signed in is a check box on the sign-in screen and on the new account screen, and it can be ticked at any time,
 * before or after the name is typed. The device keeps it as the player left it (the stored "stay", "on" or "off"). Until
 * the player has chosen, the platform's pf_param("stay") says whether it starts checked, and it starts unchecked where
 * the platform says nothing. So a password manager that fills the form and sends it finds the box the way the player
 * set it. On the web the box is the form's own, and the form tells the core about it.
 *
 * Stay signed in: right after the password, KEY NEW asks the server for a sign-in key for this machine. On the web
 * the reply's handle goes to the platform's session (a cookie the page never reads). Elsewhere the key is kept in
 * the platform's storage and answers the password question the next time. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"

/* the kinds of sign-in step Play can show: text, secret, yes or no, info and more */
#define CAPS "caps=tsyim"

typedef struct {
    char field[24], label[64], info[480];
    int secret, yn, cred, isnew, show;      /* show: the answer "show" reads the terms */
} ask_t;

static struct {
    int mode;                   /* 0 sign in, 1 a new account */
    int stage;                  /* 0 the name, 1 a question of the server's */
    int busy, good, stay, stay_read;
    char msg[200];
    ui_field_t name, secret, step;
    ask_t ask;
    char flow_name[16];
    int flow_stay, flow_key;    /* staying signed in after this; signing in with the kept key */
    char typed[80];             /* the password typed with the name, for the first question that asks for it */
    int gen;
} S;

/* the password change, in a window over the screen */
static struct {
    int up, busy, done;
    ask_t ask;
    ui_field_t f;
    char msg[160];
} P;

/* ---- the platform's sign-in form: opened, moved and closed as the screen needs it ---------------------------- */
static int cred_kind, cred_wanted;
static char cred_name[16];
static void cred_want(int kind, const char *name, const char *label, const char *button) {
    /* a window over the screen has the keys and the pointer: the form waits under it */
    if (app_modal_open() && A.screen == SC_SIGNIN) return;
    cred_wanted = kind;
    if (kind == cred_kind && s_eq(name, cred_name)) return;
    if (cred_kind) pf_cred_close();
    cred_kind = kind;
    s_cpy(cred_name, name, sizeof cred_name);
    pf_cred_open(kind, name, label, button);
}
void auth_frame_begin(void) { cred_wanted = 0; }
/* a new question: the form opens again, empty */
static void cred_reset(void) { if (cred_kind) pf_cred_close(); cred_kind = 0; cred_name[0] = 0; }
const char *auth_info(void) { return S.ask.info; }      /* the explanation shown with the question, for the tests */
void auth_frame_end(void) { if (cred_kind && !cred_wanted) { pf_cred_close(); cred_kind = 0; cred_name[0] = 0; } }
static int web_form(void) { return pf_has(PF_CREDENTIALS); }

/* ---- Stay signed in, kept on the device ----------------------------------------------------------------------- */
static void stay_read(void) {
    char v[8];
    if (S.stay_read) return;
    S.stay_read = 1;
    /* what the player left, "on" or "off", comes first. Without it the platform's suggestion decides, and the box starts unchecked where it says nothing. */
    if (pf_store_get("stay", v, sizeof v) >= 0 && (s_eq(v, "on") || s_eq(v, "off"))) S.stay = s_eq(v, "on");
    else S.stay = pf_param("stay", v, sizeof v) >= 0 && s_eq(v, "on");
}
static void stay_set(int on) {
    S.stay = on ? 1 : 0;
    S.stay_read = 1;
    pf_store_set("stay", S.stay ? "on" : "off");
}
void signin_stay(int on) { stay_set(on); }
int signin_stay_is(void) { stay_read(); return S.stay; }

/* ---- the replies ---------------------------------------------------------------------------------------------- */
static void parse_ask(const char *line, ask_t *a) {
    s_words w;
    int i;
    s_split(&w, line);
    memset(a, 0, sizeof *a);
    s_cpy(a->field, s_word(&w, 1), sizeof a->field);
    s_cpy(a->label, w.n > 2 ? w.w[2] : w.w[1], sizeof a->label);
    a->show = s_eq(a->field, "agree") && strstr(a->label, "or show") != 0;
    for (i = 3; i < w.n; i++) {
        if (s_eq(w.w[i], "secret")) a->secret = 1;
        else if (s_eq(w.w[i], "yn")) a->yn = 1;
        else if (s_eq(w.w[i], "cred")) a->cred = 1;
        else if (s_eq(w.w[i], "new")) a->isnew = 1;
    }
}
/* The INFO lines as paragraphs: the server wraps them to fit its lines, so they are joined again, and an empty one starts
 * a new paragraph. The lines of the agreement are short on purpose, each is a line of its own (the address of the terms is
 * one), so they stay as they came. */
static void info_of(const pn_reply *r, char *out, int size, int keep_lines) {
    int i, gap = 0;
    out[0] = 0;
    for (i = 0; i < r->n; i++) if (pn_is(r->lines[i], "INFO")) {
        char t[160];
        pn_field(r->lines[i], 1, t, sizeof t);
        if (!t[0]) { gap = 1; continue; }
        if (out[0]) s_cat(out, keep_lines || gap ? "\n" : " ", size);
        s_cat(out, t, size);
        gap = 0;
    }
}
/* the terms, when the reply to "show" carries them as TEXT lines, in a window that scrolls */
static void show_text_of(const pn_reply *r) {
    int i, any = 0;
    for (i = 0; i < r->n; i++) if (pn_is(r->lines[i], "TEXT")) {
        char t[160];
        if (!any) { app_text_open("Terms and privacy"); any = 1; }
        pn_field(r->lines[i], 1, t, sizeof t);
        app_text_add(t);
    }
}
/* the one-time handle a sign-in carries (the line HANDLE), which the platform trades for its session */
static int handle_of(const pn_reply *r, char *out, int size) {
    int i;
    out[0] = 0;
    for (i = 0; i < r->n; i++) if (pn_is(r->lines[i], "HANDLE")) return pn_field(r->lines[i], 1, out, size) && out[0];
    return 0;
}

void signin_show(const char *msg, int good) {
    A.screen = SC_SIGNIN;
    S.stage = 0; S.busy = 0;
    s_cpy(S.msg, msg, sizeof S.msg);
    S.good = good;
    S.name.max = 12; S.secret.max = 28; S.secret.kind = 2; S.step.max = 64;
    if (S.flow_name[0] && !S.name.text[0]) ui_field_set(&S.name, S.flow_name);
    S.stay_read = 0;        /* read again from the device, which may have changed since the last time */
    stay_read();
    S.gen++;
    ui_focus(0);
    pf_label("ParlorNet Play. Sign in.");
    pf_redraw();
}

static void on_key(void *ctx, const pn_reply *r) {
    char h[40], key[40];
    if (UNGEN(ctx) != S.gen) return;
    if (pn_ok(r)) {
        pn_field(r->final, 1, key, sizeof key);
        if (handle_of(r, h, sizeof h) && pf_has(PF_SESSION)) pf_session_keep(h);
        else if (!pf_has(PF_SESSION) && strlen(key) == 22) {
            char kept[48];
            s_fmt(kept, sizeof kept, "%s.%s", S.flow_name, key);
            pf_store_set("key", kept);
        }
    }
    app_signed_in(S.flow_name);
}

static void on_step(void *ctx, const pn_reply *r) {
    char h[40];
    if (UNGEN(ctx) != S.gen) return;
    S.busy = 0;
    if (pn_is(r->final, "ASK")) {
        ask_t a;
        parse_ask(r->final, &a);
        /* the password typed with the name answers the question for it */
        if (a.cred && !a.isnew && S.typed[0]) {
            char line[128], clean[96];
            pn_clean(S.typed, clean, sizeof clean);
            s_fmt(line, sizeof line, "ANSWER\t%s\t%s", a.field, clean);
            S.typed[0] = 0;
            S.busy = 1;
            pn_req(line, on_step, GEN(S.gen));
            return;
        }
        {
            /* a question asked again keeps its explanation, when the server's reply brought none */
            char kept[480];
            int same = S.stage == 1 && s_eq(S.ask.field, a.field);
            s_cpy(kept, S.ask.info, sizeof kept);
            S.ask = a;
            cred_reset();
            info_of(r, S.ask.info, sizeof S.ask.info, s_eq(a.field, "agree"));
            if (!S.ask.info[0] && same) s_cpy(S.ask.info, kept, sizeof S.ask.info);
            show_text_of(r);
        }
        S.stage = 1;
        S.msg[0] = 0;
        ui_field_set(&S.step, "");
        S.step.kind = a.secret ? 2 : s_eq(a.field, "email") ? 1 : 0;
        S.step.max = a.secret ? 28 : 64;
        pf_say(a.label);
        ui_focus(0);
        pf_redraw();
        return;
    }
    if (pn_ok(r)) {
        if (handle_of(r, h, sizeof h) && pf_has(PF_SESSION)) pf_session_keep(h);
        S.typed[0] = 0;
        if (S.flow_stay) { S.flow_stay = 0; pn_req("KEY\tNEW\tPlay", on_key, GEN(S.gen)); return; }
        S.flow_key = 0;
        app_signed_in(S.flow_name);
        return;
    }
    /* refused: the server's words, or plainer ones for the two that are common */
    {
        char m[200];
        pn_err_text(r->final, m, sizeof m);
        if (pn_err_is(r->final, "NOPLAYER")) s_fmt(m, sizeof m, "There is no account named %s. Choose New account to make one.", S.flow_name);
        if (pn_err_is(r->final, "NAMEINUSE")) s_fmt(m, sizeof m, "The name %s is taken. Sign in if it is yours.", S.flow_name);
        if (pn_err_is(r->final, "NOKEY")) { pf_store_set("key", 0); S.flow_key = 0; }
        S.typed[0] = 0;
        signin_show(m, 0);
        ui_field_set(&S.name, S.flow_name);
    }
}

static void pwd_answer(const char *v);

static int name_ok(const char *n) {
    int i;
    for (i = 0; n[i]; i++) {
        char c = n[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return i >= 1 && i <= 12;
}

static void submit(const char *name, const char *secret) {
    char line[64], n[16];
    int i = 0;
    while (*name == ' ') name++;
    s_cpy(n, name, sizeof n);
    i = (int)strlen(n);
    while (i && n[i - 1] == ' ') n[--i] = 0;
    if (!name_ok(n)) { s_cpy(S.msg, "A name has up to 12 letters, digits, - or _.", sizeof S.msg); S.good = 0; pf_redraw(); return; }
    if (S.busy) return;
    s_cpy(S.flow_name, n, sizeof S.flow_name);
    S.flow_stay = S.stay && !A.auth_none;
    S.flow_key = 0;
    s_cpy(S.typed, S.mode == 0 ? secret : "", sizeof S.typed);
    S.busy = 1;
    S.msg[0] = 0;
    s_fmt(line, sizeof line, "%s\t%s\t%s", S.mode == 1 ? "REGISTER" : "SIGNIN", n, CAPS);
    pn_req(line, on_step, GEN(S.gen));
    pf_redraw();
}

static void answer(const char *value) {
    char line[128], clean[96];
    if (!value[0] || S.stage != 1 || S.busy) return;
    S.busy = 1;
    pn_clean(value, clean, sizeof clean);
    s_fmt(line, sizeof line, "ANSWER\t%s\t%s", S.ask.field, clean);
    pn_req(line, on_step, GEN(S.gen));
    ui_field_set(&S.step, "");
    pf_redraw();
}

/* a question cancelled: the server's dialog on this connection ends with it, so the connection starts again */
static void cancel(void) {
    S.stage = 0; S.busy = 0; S.gen++;
    app_reconnect();
}

void signin_cred(const char *name, const char *secret) {
    if (A.screen == SC_SIGNIN && S.stage == 0) submit(name, secret);
    else if (A.screen == SC_SIGNIN && S.stage == 1) answer(secret);
    else if (P.up) pwd_answer(secret);
}
void signin_cred_cancel(void) { if (A.screen == SC_SIGNIN && S.stage == 1) cancel(); else if (P.up) P.up = 0; }

/* A kept key signs in by itself after the greeting, on a platform that keeps no session. */
int auth_try_key(void) {
    char kept[48], line[80];
    char *dot;
    if (pf_has(PF_SESSION) || pf_store_get("key", kept, sizeof kept) <= 0 || !(dot = strchr(kept, '.'))) return 0;
    *dot = 0;
    if (!name_ok(kept)) return 0;
    S.gen++;
    s_cpy(S.flow_name, kept, sizeof S.flow_name);
    S.flow_key = 1; S.flow_stay = 0; S.typed[0] = 0; S.busy = 1;
    s_fmt(line, sizeof line, "SIGNIN\t%s\t%s\tkey=%s", kept, CAPS, dot + 1);
    pn_req(line, on_step, GEN(S.gen));
    return 1;
}

/* ---- the screen ------------------------------------------------------------------------------------------------- */
static float label_h(const char *t, float x, float y, float h) {
    float s = ui_scale();
    gx_text(t, x, y + h * 0.42f, 14.5f * s, 400, UI_MUTED, 1, GX_LEFT);
    return h;
}
static float label(const char *t, float x, float y) { return label_h(t, x, y, 24 * ui_scale()); }

void signin_draw(app_area a) {
    float s = ui_scale(), w = a.w < 440 * s + 32 * s ? a.w - 32 * s : 440 * s, x = a.x + (a.w - w) / 2, top, y, ix, iw, fh = 42 * s;
    int id = ui_id("signin", 0), web = web_form(), pw = S.mode == 0 && !A.auth_none;
    /* a short screen, such as a phone with its keyboard up: the heading, the server's line and the hint go, so that the
     * fields, Stay signed in and the button all stay in sight, with the box and the button side by side */
    int compact = a.h < 480 * s, box = !A.auth_none;
    float est = 520 * s, bw, bx, lh = (compact ? 19 : 24) * s;
    char line[160];
    stay_read();
    y = compact ? a.y + 4 * s : a.y + (a.h - est) / 2;
    if (y < a.y + 20 * s && !compact) y = a.y + 20 * s;
    top = card_begin(id, x, y, w, 0, 0);
    ix = x + 18 * s; iw = w - 36 * s;
    if (!compact) {
        gx_text(S.mode == 0 ? "Sign in" : "New account", ix, top + 16 * s, 30 * s, 600 | TX_SERIF, UI_INK, 1, GX_LEFT);
        top += 44 * s;
        s_fmt(line, sizeof line, "Server %s.%s", A.server, A.signup_email ? " New accounts get a password by email." : "");
        top += ui_para(line, ix, top, iw, 14.5f * s, 400, UI_MUTED, 1) + 8 * s;
    }
    if (S.stage == 0) {
        /* the two tabs */
        gx_fill(ix, top, iw, 44 * s, 0x14181c, 1, 10 * s);
        if (ui_button(ui_id("signin", 1), ix + 4 * s, top + 4 * s, iw / 2 - 6 * s, 36 * s, "Sign in", S.mode == 0 ? UI_PLAIN : UI_QUIET, 1)) { S.mode = 0; S.msg[0] = 0; }
        if (ui_button(ui_id("signin", 2), ix + iw / 2 + 2 * s, top + 4 * s, iw / 2 - 6 * s, 36 * s, "New account", S.mode == 1 ? UI_PLAIN : UI_QUIET, 1)) { S.mode = 1; S.msg[0] = 0; }
        top += (compact ? 50 : 58) * s;
        top += label_h("Your name", ix, top, lh);
        if (web && pw) {
            gx_box b;
            memset(&b, 0, sizeof b);
            b.color = 0x12161a; b.radius = 9 * s; b.line = 1 * s; b.edge = UI_LINE;
            cred_want(PF_CRED_SIGNIN, S.flow_name, A.cred_label, "Sign in");
            gx_rect(ix, top, iw, fh, &b);
            pf_cred_place(0, (int)ix, (int)top, (int)iw, (int)fh);
        } else if (ui_field(ui_id("signin", 3), ix, top, iw, fh, &S.name, "", "Your name") && !pw) submit(S.name.text, "");
        top += fh + 4 * s;
        if (!compact) top += ui_para("Use up to 12 letters, digits, - or _.", ix, top, iw, 13 * s, 400, UI_MUTED, 1) + 6 * s;
        if (pw) {
            top += label_h(A.cred_label, ix, top, lh);
            if (web) {
                gx_box b;
                memset(&b, 0, sizeof b);
                b.color = 0x12161a; b.radius = 9 * s; b.line = 1 * s; b.edge = UI_LINE;
                gx_rect(ix, top, iw, fh, &b);
                pf_cred_place(1, (int)ix, (int)top, (int)iw, (int)fh);
            } else if (ui_field(ui_id("signin", 4), ix, top, iw, fh, &S.secret, "", A.cred_label)) submit(S.name.text, S.secret.text);
            top += fh + (compact ? 6 : 10) * s;
        }
        /* Stay signed in, 44 points high with its label inside what is pressed, before the button. The core draws the box
         * only where the platform's form holds a box of its own over it. */
        bx = ix; bw = iw;
        if (box) {
            float cw = compact ? gx_measure("Stay signed in", 15 * s, 400) + 40 * s : iw;
            if (web && pw) {
                ui_check_h(0, ix, top, cw, 44 * s, "Stay signed in", S.stay);
                pf_cred_place(3, (int)ix, (int)top, (int)cw, (int)(44 * s));
            } else if (ui_check_h(ui_id("signin", 5), ix, top, cw, 44 * s, "Stay signed in", S.stay)) stay_set(!S.stay);
            if (compact) { bx = ix + cw + 8 * s; bw = iw - cw - 8 * s; }
            else top += 48 * s;
        }
        if (ui_button(ui_id("signin", 6), bx, top, bw, 44 * s, S.busy ? "Signing in" TX_ELLIPSIS : S.mode == 0 ? "Sign in" : "Make the account", UI_PRIMARY, !S.busy || (web && pw)) && !(web && pw))
            submit(S.name.text, S.secret.text);
        if (web && pw) pf_cred_place(2, (int)bx, (int)top, (int)bw, (int)(44 * s));
        top += 44 * s;
    } else {
        ask_t *q = &S.ask;
        if (q->info[0]) top += ui_para(q->info, ix, top, iw, 15 * s, 400, UI_INK, 1) + 10 * s;
        top += label(q->label, ix, top);
        if (q->yn) {
            if (ui_button(ui_id("signin", 7), ix, top, iw / 2 - 4 * s, 44 * s, "Yes", UI_PRIMARY, !S.busy)) answer("y");
            if (ui_button(ui_id("signin", 8), ix + iw / 2 + 4 * s, top, iw / 2 - 4 * s, 44 * s, "No", UI_PLAIN, !S.busy)) answer("n");
            top += 54 * s;
        } else {
            if (q->secret && web) {
                gx_box b;
                memset(&b, 0, sizeof b);
                b.color = 0x12161a; b.radius = 9 * s; b.line = 1 * s; b.edge = UI_LINE;
                cred_want(q->isnew ? PF_CRED_NEW : q->cred ? PF_CRED_CURRENT : PF_CRED_SECRET, S.flow_name, q->label, "Continue");
                gx_rect(ix, top, iw, fh, &b);
                pf_cred_place(1, (int)ix, (int)top, (int)iw, (int)fh);
            } else if (ui_field(ui_id("signin", 9), ix, top, iw, fh, &S.step, "", q->label)) answer(S.step.text);
            if (!ui_focused() && !(q->secret && web)) ui_focus(ui_id("signin", 9));
            top += fh + 12 * s;
            if (ui_button(ui_id("signin", 10), ix, top, iw / 2 - 4 * s, 44 * s, "Continue", UI_PRIMARY, !S.busy || (q->secret && web)) && !(q->secret && web))
                answer(S.step.text);
            if (q->secret && web) pf_cred_place(2, (int)ix, (int)top, (int)(iw / 2 - 4 * s), (int)(44 * s));
        }
        if (ui_button(ui_id("signin", 11), ix + (q->yn ? 0 : iw / 2 + 4 * s), top, q->yn ? iw : iw / 2 - 4 * s, 44 * s, "Cancel", UI_PLAIN, 1)) cancel();
        top += 44 * s;
        if (q->show) {
            /* the server offers the terms to read before they are agreed to */
            top += 8 * s;
            if (ui_button(ui_id("signin", 14), ix, top, iw, 40 * s, "Read the terms", UI_PLAIN, !S.busy)) answer("show");
            top += 40 * s;
        }
    }
    if (S.msg[0]) top += 10 * s + ui_para(S.msg, ix, top + 10 * s, iw, 15 * s, 400, S.good ? UI_OK : UI_DANGER, 1);
    top += 12 * s;
    if (A.classic[0]) {
        ui_seg seg[3];
        int pressed = -1;
        seg[0].text = "You reach the same players and tables whichever way you play. The "; seg[0].link = 0; seg[0].color = UI_MUTED; seg[0].weight = 400;
        seg[1].text = "classic pages"; seg[1].link = ui_id("signin", 12); seg[1].color = UI_ACCENT2; seg[1].weight = 400;
        seg[2].text = " work in any browser."; seg[2].link = 0; seg[2].color = UI_MUTED; seg[2].weight = 400;
        top += ui_rich(seg, 3, ix, top, iw, 13 * s, 1, &pressed);
        if (pressed == 1) { char u[200]; s_fmt(u, sizeof u, "%swelcome.htm", A.classic); pf_open_url(u); }
    }
    if (A.terms[0]) {
        top += 8 * s;
        /* the terms and privacy statement read here, and the page itself in the browser */
        if (ui_link(ui_id("signin", 13), ix, top + 10 * s, "Terms and privacy", 13 * s)) app_show_terms();
        if (ui_link(ui_id("signin", 15), ix + gx_measure("Terms and privacy", 13 * s, 600) + 18 * s, top + 10 * s, "The page on the web", 13 * s)) pf_open_url(A.terms);
        top += 24 * s;
    }
    card_end(id, top);
    /* a window over the screen has the focus, not the field behind it */
    if (!ui_focused() && S.stage == 0 && !(web && pw) && !app_modal_open()) ui_focus(ui_id("signin", 3));
}

int signin_key(int key, int mods) {
    (void)mods;
    if (key == PN_K_ESC && S.stage == 1) { cancel(); return 1; }
    return 0;
}

/* ---- the password change ---------------------------------------------------------------------------------------- */
static void on_pwd(void *ctx, const pn_reply *r) {
    (void)ctx;
    P.busy = 0;
    if (!P.up) return;
    if (pn_is(r->final, "ASK")) {
        parse_ask(r->final, &P.ask);
        cred_reset();
        info_of(r, P.ask.info, sizeof P.ask.info, 0);
        P.f.kind = 2; P.f.max = 28;
        ui_field_set(&P.f, "");
        P.msg[0] = 0;
        pf_say(P.ask.label);
        ui_focus(0);
        return;
    }
    if (pn_ok(r)) { P.done = 1; s_cpy(P.msg, "Your password is changed. Your other sessions have ended.", sizeof P.msg); return; }
    pn_err_text(r->final, P.msg, sizeof P.msg);
    P.done = 1;
}
static void pwd_answer(const char *v) {
    char line[128], clean[96];
    if (!v[0] || P.busy) return;
    P.busy = 1;
    pn_clean(v, clean, sizeof clean);
    s_fmt(line, sizeof line, "ANSWER\t%s\t%s", P.ask.field, clean);
    pn_req(line, on_pwd, 0);
    ui_field_set(&P.f, "");
}
void auth_change_password(void) {
    memset(&P, 0, sizeof P);
    P.up = 1; P.busy = 1;
    pn_req("PASSWORD", on_pwd, 0);
    pf_redraw();
}
int auth_is_open(void) { return P.up; }

void auth_draw(void) {
    float s = ui_scale(), fh = 42 * s, h;
    int closed = 0, web = web_form();
    ui_rect in;
    h = (P.ask.info[0] ? ui_para(P.ask.info, 0, 0, 476 * s, 15 * s, 400, UI_INK, 0) + 10 * s : 0) + 220 * s;
    in = ui_modal_begin(ui_id("pwd", 0), 520 * s, h, "Change your password", &closed);
    if (P.done || (!P.ask.field[0] && !P.busy)) {
        ui_para(P.msg[0] ? P.msg : "", in.x, in.y, in.w, 15 * s, 400, UI_INK, 1);
        if (ui_button(ui_id("pwd", 1), in.x + in.w - 110 * s, in.y + in.h - 44 * s, 110 * s, 44 * s, "Close", UI_PRIMARY, 1)) closed = 1;
    } else if (P.ask.field[0]) {
        float y = in.y;
        if (P.ask.info[0]) y += ui_para(P.ask.info, in.x, y, in.w, 15 * s, 400, UI_INK, 1) + 10 * s;
        y += label(P.ask.label, in.x, y);
        if (web) {
            gx_box b;
            memset(&b, 0, sizeof b);
            b.color = 0x12161a; b.radius = 9 * s; b.line = 1 * s; b.edge = UI_LINE;
            cred_want(P.ask.isnew ? PF_CRED_NEW : PF_CRED_CURRENT, A.me, P.ask.label, "Continue");
            gx_rect(in.x, y, in.w, fh, &b);
            pf_cred_place(1, (int)in.x, (int)y, (int)in.w, (int)fh);
        } else if (ui_field(ui_id("pwd", 2), in.x, y, in.w, fh, &P.f, "", P.ask.label)) pwd_answer(P.f.text);
        if (!web && !ui_focused()) ui_focus(ui_id("pwd", 2));
        y += fh + 12 * s;
        if (ui_button(ui_id("pwd", 3), in.x + in.w - 230 * s, y, 110 * s, 44 * s, "Cancel", UI_PLAIN, 1)) closed = 1;
        if (ui_button(ui_id("pwd", 4), in.x + in.w - 110 * s, y, 110 * s, 44 * s, "Continue", UI_PRIMARY, !P.busy) && !web) pwd_answer(P.f.text);
        if (web) pf_cred_place(2, (int)(in.x + in.w - 110 * s), (int)y, (int)(110 * s), (int)(44 * s));
        if (P.msg[0]) ui_para(P.msg, in.x, y + 54 * s, in.w, 15 * s, 400, UI_DANGER, 1);
    } else gx_text("Asking the server" TX_ELLIPSIS, in.x, in.y + 12 * s, 15 * s, 400, UI_MUTED, 1, GX_LEFT);
    ui_modal_end();
    if (closed) { P.up = 0; pf_redraw(); }
}
