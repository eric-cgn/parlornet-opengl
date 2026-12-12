/* ParlorNet Play's core: Settings, in a window over the screen. Sounds and less motion are kept on this machine
 * (pf_store). The side of the Backgammon home board (PREFS bghome), the Grid Words and Rummy Tile colors (PREFS gwcolors
 * and rtcolors) and the kinds of notification (the server's notify key) are kept with the account. Notifications
 * themselves are turned on in each browser (PF_PUSH). The password is changed here too (PWD). */
#include <math.h>
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"
#include "pal.h"

static const char *KIND[3] = {"turn", "end", "join"};
static const char *KIND_TEXT[3] = {"It's my turn", "A game I'm in ends", "Someone sits down at my table"};

static struct {
    int up, help, gen;
    int sound, motion, left, detail, large, autoturn;
    unsigned base[2][PAL_ELEMENTS];
    int edit[2];                /* the element whose color is being set, or -1 */
    int hue, sat, val;
    ui_field_t hex;
    int push_state, push_busy, kinds[3], kinds_known, push_good;
    char push_msg[200], msg[160];
    float content;
} T;

/* ---- notifications ---------------------------------------------------------------------------------------------- */
static void on_notify(void *ctx, const pn_reply *r) {
    int i, k;
    if (UNGEN(ctx) != T.gen) return;
    T.kinds[0] = T.kinds[1] = 1; T.kinds[2] = 0;
    for (i = 0; i < r->n; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (s_eq(s_word(&w, 0), "PREF") && s_eq(s_word(&w, 1), "notify")) {
            const char *v = s_word(&w, 2);
            for (k = 0; k < 3; k++) T.kinds[k] = strstr(v, KIND[k]) != 0;
            s_cpy(A.notify, v, sizeof A.notify);
        }
    }
    T.kinds_known = 1;
}
static void kinds_text(char *out, int size) {
    int k;
    out[0] = 0;
    for (k = 0; k < 3; k++) if (T.kinds[k]) { if (out[0]) s_cat(out, ",", size); s_cat(out, KIND[k], size); }
    if (!out[0]) s_cpy(out, "-", size);
}
void settings_push_off_done(void);
void settings_push_state(int state, const char *kinds) {
    (void)kinds;
    T.push_state = state;
    T.push_busy = 0;
    settings_push_off_done();
}
void settings_push_error(const char *text) {
    s_cpy(T.push_msg, text, sizeof T.push_msg);
    T.push_good = 0; T.push_busy = 0;
    settings_push_off_done();
}

/* ---- colors: hue, saturation and brightness, and back ----------------------------------------------------------- */
static void to_hsv(unsigned c, int *h, int *s, int *v) {
    float r = ((c >> 16) & 255) / 255.0f, g = ((c >> 8) & 255) / 255.0f, b = (c & 255) / 255.0f;
    float mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b), d = mx - mn, hh = 0;
    if (d > 0) {
        if (mx == r) hh = (g - b) / d; else if (mx == g) hh = 2 + (b - r) / d; else hh = 4 + (r - g) / d;
        hh *= 60;
        if (hh < 0) hh += 360;
    }
    *h = (int)(hh + 0.5f); *s = mx > 0 ? (int)(d / mx * 100 + 0.5f) : 0; *v = (int)(mx * 100 + 0.5f);
}
static unsigned from_hsv(int h, int s, int v) {
    float S = s / 100.0f, V = v / 100.0f, c = V * S, hh = (h % 360) / 60.0f, x, r = 0, g = 0, b = 0, m;
    int i = (int)hh;
    x = c * (1 - (float)fabs(fmod(hh, 2.0) - 1));
    switch (i) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    m = V - c;
    return ((unsigned)((r + m) * 255 + 0.5f) << 16) | ((unsigned)((g + m) * 255 + 0.5f) << 8) | (unsigned)((b + m) * 255 + 0.5f);
}
static void hex_of(unsigned c, char *out) {
    int k;
    out[0] = '#';
    for (k = 6; k >= 1; k--) { out[k] = "0123456789abcdef"[c & 15]; c >>= 4; }
    out[7] = 0;
}

void settings_open(void) {
    char line[24];
    T.gen++;
    T.up = 1; T.help = 0;
    T.sound = A.sound; T.motion = A.less_motion; T.left = A.bg_left; T.detail = A.detail; T.large = A.large; T.autoturn = A.auto_turn;
    pal_base(PAL_GW, T.base[PAL_GW]); pal_base(PAL_RT, T.base[PAL_RT]);
    T.edit[0] = T.edit[1] = -1;
    T.msg[0] = 0; T.push_msg[0] = 0; T.kinds_known = 0;
    T.push_state = -1;
    if (A.me[0]) safety_settings_ask();
    if (A.me[0] && pf_has(PF_PUSH)) {
        s_cpy(line, "PREFS\tGET\tnotify", sizeof line);
        pn_req(line, on_notify, GEN(T.gen));
        pf_push_state();
    }
    ui_focus(0);
    pf_redraw();
}
int settings_is_open(void) { return T.up; }

static void on_saved(void *ctx, const pn_reply *r) {
    (void)ctx;
    if (!pn_ok(r)) pn_err_text(r->final, T.msg, sizeof T.msg);
}

static void save(void) {
    char v[96], line[120], kinds[24];
    int fam;
    A.sound = T.sound; A.less_motion = T.motion; A.auto_turn = T.autoturn;
    pf_store_set("autoturn", A.auto_turn ? "on" : "off");
    if (T.detail != A.detail) { A.detail = T.detail; gx_set_detail(A.detail); pf_store_set("detail", A.detail == GX_LOW ? "low" : "high"); }
    if (T.large != A.large) { A.large = T.large; gx_set_large(A.large); pf_store_set("large", A.large ? "on" : "off"); }
    pf_store_set("sound", A.sound ? "on" : "off");
    pf_store_set("motion", A.less_motion ? "less" : "more");
    if (A.me[0]) {
        if (T.left != A.bg_left) {
            A.bg_left = T.left;
            app_send(A.bg_left ? "PREFS\tSET\tbghome\tleft" : "PREFS\tSET\tbghome\tright");
            table_bghome_changed();
        }
        for (fam = 0; fam < 2; fam++) {
            pal_encode(fam, T.base[fam], v, sizeof v);
            if (s_eq(v, pal_value(fam)) || (!pal_value(fam)[0] && s_eq(v, pal_default(fam)))) continue;
            if (!pal_have(fam) && s_eq(v, pal_default(fam))) continue;
            s_fmt(line, sizeof line, "PREFS\tSET\t%s\t%s", fam == PAL_GW ? "gwcolors" : "rtcolors", v);
            pn_req(line, on_saved, 0);
            if (fam == PAL_GW) pal_gw_set(v); else pal_rt_set(v);
        }
        table_palette_changed();
        if (pf_has(PF_PUSH) && T.kinds_known) {
            kinds_text(kinds, sizeof kinds);
            if (!s_eq(kinds, A.notify[0] ? A.notify : "turn,end")) { pf_push_kinds(kinds); s_cpy(A.notify, kinds, sizeof A.notify); }
        }
    }
    T.up = 0;
    pf_redraw();
}

/* ---- drawing ----------------------------------------------------------------------------------------------------- */
static float section(const char *title, float x, float y, float w) {
    float s = ui_scale();
    gx_fill(x, y, w, 1 * s, UI_LINE, 1, 0);
    gx_text(title, x, y + 22 * s, 17 * s, 600 | TX_SERIF, UI_HEAD, 1, GX_LEFT);
    return 40 * s;
}

static void gw_preview(float x, float y, float w, const unsigned *base) {
    gw_pal d;
    float s = ui_scale(), c = 52 * s, pad = 6 * s, X;
    static const char *LBL[5] = {"", "3W", "2W", "3L", "2L"};
    int i;
    pal_gw_derive(base, &d);
    if (w < 7 * (c + pad)) c = w / 7 - pad;
    gx_fill(x, y, w, c + 2 * pad, d.board, 1, 8 * s);
    for (i = 0; i < 5; i++) {
        unsigned col = i == 0 ? d.board : i == 1 ? d.tw : i == 2 ? d.dw : i == 3 ? d.tl : d.dl;
        unsigned ink = i == 1 ? d.label_tw : i == 2 ? d.label_dw : i == 3 ? d.label_tl : d.label_dl;
        gx_box b;
        X = x + pad + i * (c + pad);
        memset(&b, 0, sizeof b);
        b.color = col; b.line = 2 * s; b.edge = d.grid;
        gx_rect(X, y + pad, c, c, &b);
        if (i) {
            gx_text(LBL[i], X + c / 2, y + pad + c / 2, 16 * s, 700, ink, 1, GX_CENTER);
            if (i <= 2) { memset(&b, 0, sizeof b); b.fill = GX_NOFILL; b.line = 1.5f * s; b.edge = ink; gx_rect(X + 5 * s, y + pad + 5 * s, c - 10 * s, c - 10 * s, &b); }
        }
    }
    for (i = 0; i < 2; i++) {
        X = x + pad + (5 + i) * (c + pad);
        gx_fill(X, y + pad, c, c, d.tile, 1, 7 * s);
        gx_text(i ? "Q" : "A", X + c * 0.46f, y + pad + c * 0.54f, 26 * s, 700, d.letter, 1, GX_CENTER);
        gx_text(i ? "10" : "1", X + c - 5 * s, y + pad + c - 9 * s, 10.5f * s, 600, d.points, 1, GX_RIGHT);
    }
}

static void rt_preview(float x, float y, float w, const unsigned *base) {
    rt_pal d;
    float s = ui_scale(), tw = 44 * s, th = 60 * s, pad = 10 * s;
    static const char *T5[5] = {"7", "8", "9", "10", ""};
    int i;
    pal_rt_derive(base, &d);
    if (w > 5 * (tw + pad) + pad) w = 5 * (tw + pad) + pad;
    gx_fill(x, y, w, th + 2 * pad, d.table, 1, 8 * s);
    for (i = 0; i < 5; i++) {
        float X = x + pad + i * (tw + pad);
        unsigned ink = i == 0 ? d.r : i == 1 ? d.b : i == 2 ? d.k : i == 3 ? d.y : d.ink;
        gx_fill(X, y + pad, tw, th, d.tile, 1, 6 * s);
        if (i < 4) gx_text(T5[i], X + tw / 2, y + pad + th * 0.53f, 24 * s, 700, ink, 1, GX_CENTER);
        else gx_text(TX_STAR, X + tw / 2, y + pad + th * 0.5f, 30 * s, 700, ink, 1, GX_CENTER);
    }
}

/* a family's presets, its swatches and, for the one picked, sliders to set its color */
static float colors(int fam, float x, float y, float w) {
    float s = ui_scale(), y0 = y, cx = x, bh = 38 * s;
    int i, n = pal_presets(fam), k;
    char v[96];
    unsigned c[PAL_ELEMENTS];
    pal_encode(fam, T.base[fam], v, sizeof v);
    for (i = 0; i <= n; i++) {
        const char *name = i < n ? pal_preset_name(fam, i) : "Your own";
        float bw = gx_measure(name, 14 * s, 600) + 26 * s;
        int on;
        if (i < n) pal_preset_colors(fam, i, c);
        on = i < n ? !memcmp(c, T.base[fam], sizeof c) : s_starts(v, "custom:");
        if (cx > x && cx + bw > x + w) { cx = x; y += bh + 6 * s; }
        if (ui_button(ui_id(fam ? "rtpre" : "gwpre", i), cx, y, bw, bh, name, on ? UI_ON : UI_PLAIN, i < n) && i < n) {
            memcpy(T.base[fam], c, sizeof c);
            T.edit[fam] = -1;
        }
        cx += bw + 6 * s;
    }
    y += bh + 10 * s;
    /* the swatches */
    {
        int per = w >= 680 * s ? 4 : w >= 480 * s ? 3 : w >= 300 * s ? 2 : 1;
        float cw = (w - (per - 1) * 10 * s) / per;
        for (k = 0; k < PAL_ELEMENTS; k++) {
            float sx = x + (k % per) * (cw + 10 * s), sy = y + (k / per) * 42 * s;
            char lab[64];
            gx_box b;
            s_fmt(lab, sizeof lab, "%s color", pal_element(fam, k));
            if (T.edit[fam] == k) {
                memset(&b, 0, sizeof b);
                b.color = 0x2b2518; b.radius = 9 * s; b.line = 2 * s; b.edge = UI_ACCENT;
                gx_rect(sx, sy, cw, 36 * s, &b);
            }
            if (ui_button(ui_id(fam ? "rtsw" : "gwsw", k), sx, sy, cw, 36 * s, lab, UI_HIT, 1)) {
                T.edit[fam] = T.edit[fam] == k ? -1 : k;
                to_hsv(T.base[fam][k], &T.hue, &T.sat, &T.val);
                hex_of(T.base[fam][k], lab);
                T.hex.max = 7;
                ui_field_set(&T.hex, lab);
            }
            ui_clip(sx, sy, cw - 52 * s, 36 * s);
            gx_text(pal_element(fam, k), sx + 8 * s, sy + 18 * s, 14 * s, 400, UI_INK, 1, GX_LEFT);
            ui_unclip();
            memset(&b, 0, sizeof b);
            b.color = T.base[fam][k]; b.radius = 6 * s; b.line = 1 * s; b.edge = 0x5a6573;
            gx_rect(sx + cw - 48 * s, sy + 5 * s, 42 * s, 26 * s, &b);
        }
        y += ((PAL_ELEMENTS + per - 1) / per) * 42 * s + 4 * s;
    }
    if (T.edit[fam] >= 0) {
        int e = T.edit[fam], changed = 0;
        float lw = 90 * s;
        char hx[8];
        gx_text(pal_element(fam, e), x, y + 12 * s, 14 * s, 600, UI_INK, 1, GX_LEFT);
        y += 26 * s;
        gx_text("Hue", x, y + 16 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
        changed |= ui_slider(ui_id(fam ? "rthue" : "gwhue", 0), x + lw, y, w - lw, 32 * s, "Hue", &T.hue, 0, 359);
        y += 36 * s;
        gx_text("Saturation", x, y + 16 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
        changed |= ui_slider(ui_id(fam ? "rtsat" : "gwsat", 0), x + lw, y, w - lw, 32 * s, "Saturation", &T.sat, 0, 100);
        y += 36 * s;
        gx_text("Brightness", x, y + 16 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
        changed |= ui_slider(ui_id(fam ? "rtval" : "gwval", 0), x + lw, y, w - lw, 32 * s, "Brightness", &T.val, 0, 100);
        y += 38 * s;
        if (changed) { T.base[fam][e] = from_hsv(T.hue, T.sat, T.val); hex_of(T.base[fam][e], hx); ui_field_set(&T.hex, hx); }
        gx_text("As hex", x, y + 20 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
        if (ui_field(ui_id(fam ? "rthex" : "gwhex", 0), x + lw, y, 130 * s, 40 * s, &T.hex, "#000000", "The color as six hex digits") ||
            (strlen(T.hex.text) == 7 && T.hex.text[0] == '#')) {
            unsigned c2 = 0;
            int ok = strlen(T.hex.text) == 7, q;
            for (q = 1; q < 7 && ok; q++) {
                char ch = s_lower(T.hex.text[q]);
                if (ch >= '0' && ch <= '9') c2 = c2 * 16 + (unsigned)(ch - '0');
                else if (ch >= 'a' && ch <= 'f') c2 = c2 * 16 + (unsigned)(ch - 'a' + 10);
                else ok = 0;
            }
            if (ok && c2 != T.base[fam][e]) { T.base[fam][e] = c2; to_hsv(c2, &T.hue, &T.sat, &T.val); }
        }
        y += 50 * s;
    }
    if (fam == PAL_GW) gw_preview(x, y, w, T.base[fam]); else rt_preview(x, y, w, T.base[fam]);
    y += (fam == PAL_GW ? 66 : 82) * s;
    return y - y0;
}

static void draw_help(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W < 724 * s ? W - 24 * s : 700 * s, y, off;
    int closed = 0;
    static float content;
    static const char *PARA[] = {
        "Play can tell you when it's your turn, when a game you are playing ends and when someone sits down at a table of yours that is waiting for players, even when Play isn't open. You turn notifications on separately for each phone, tablet or computer, and in Settings you choose which of the three you want on all your devices.",
        "A notification names the game, the table's number and the other player, such as \"Your turn in Reversi. You are playing against ann at table 12.\" It never includes a move, a position, a rack, a score or anything said at the table. It travels through your browser's push service, encrypted so that the service can't read it.",
        "On a computer with Chrome, Edge, Firefox or Safari, choose Turn on for this device, and then Allow when the browser asks. If it doesn't ask, notifications were blocked for this site earlier. Allow them in the site's settings next to the address bar, reload the page and try again. The system's own notification settings must allow the browser too.",
        "On an Android phone or tablet, choose Turn on for this device, and allow the browser and then Play. Android's settings for the browser's notifications must be on as well.",
        "On an iPhone or iPad with iOS 16.4 or later, notifications come only to Play on the Home Screen. Open Play in Safari, tap Share, then Add to Home Screen. Open Play from its new icon, sign in there, and turn them on in Settings.",
        "To stop them, choose Turn off for this device. Signing out turns them off for that device too.",
        0
    };
    int k;
    ui_rect in = ui_modal_begin(ui_id("nhelp", 0), w, H - 48 * s, "How notifications work", &closed);
    off = ui_scroll_begin(ui_id("nhelp", 1), in.x, in.y, in.w, in.h - 56 * s, content);
    y = in.y + off;
    for (k = 0; PARA[k]; k++) y += ui_para(PARA[k], in.x, y, in.w - 12 * s, 15 * s, 400, UI_INK, 1) + 10 * s;
    content = y - (in.y + off);
    ui_scroll_end();
    if (ui_button(ui_id("nhelp", 2), in.x + in.w - 100 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "Close", UI_PLAIN, 1)) closed = 1;
    ui_modal_end();
    if (closed) T.help = 0;
}

void settings_draw(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W < 664 * s ? W - 24 * s : 640 * s, mh, x, y, iw, off;
    int closed = 0, i;
    ui_rect in;
    mh = T.content + 140 * s;
    if (mh > H - 24 * s) mh = H - 24 * s;
    in = ui_modal_begin(ui_id("set", 0), w, mh, "Settings", &closed);
    x = in.x; iw = in.w - 12 * s;
    off = ui_scroll_begin(ui_id("set", 1), in.x - 4 * s, in.y, in.w + 8 * s, in.h - 56 * s, T.content);
    y = in.y + off;
    gx_text("On this device", x, y + 10 * s, 14 * s, 600, UI_MUTED, 1, GX_LEFT);
    y += 22 * s;
    if (ui_check(ui_id("set", 2), x, y, 220 * s, "Sounds", T.sound)) T.sound = !T.sound;
    y += 38 * s;
    if (ui_check(ui_id("set", 3), x, y, 220 * s, "Less motion", T.motion)) T.motion = !T.motion;
    y += 38 * s;
    if (ui_check(ui_id("set", 20), x, y, iw, "Automatic roll and end of turn", T.autoturn)) T.autoturn = !T.autoturn;
    y += 42 * s;
    /* how much the program draws: fewer segments and smaller pictures for a slow graphics card or little video memory */
    gx_text("Graphics detail", x, y + 12 * s, 15 * s, 400, UI_INK, 1, GX_LEFT);
    y += 26 * s;
    {
        static const char *NAMES[2] = {"Low", "High"};
        int k;
        for (k = 0; k < 2; k++)
            if (ui_button(ui_id("setd", k), x + k * 108 * s, y, 100 * s, 38 * s, NAMES[k], T.detail == k ? UI_ON : UI_PLAIN, 1)) T.detail = k;
    }
    y += 46 * s;
    y += ui_para("Low is for old computers with very little video memory. High suits most computers from about 1999 on.", x, y, iw, 13 * s, 400, UI_MUTED, 1) + 8 * s;
    if (ui_check(ui_id("set", 21), x, y, iw, "Large textures", T.large)) T.large = !T.large;
    y += 38 * s;
    y += ui_para("Large textures make the pictures sharper and use more video memory. They work with Low or High, and the shapes stay the same.", x, y, iw, 13 * s, 400, UI_MUTED, 1) + 14 * s;
    if (A.me[0] && pf_has(PF_PUSH)) {
        const char *st = T.push_state == 2 ? "Notifications are on for this device." :
                         T.push_state == 1 ? "Notifications are off for this device." :
                         T.push_state == 3 ? "Notifications are blocked for this site in the browser's settings. How notifications work, below, says how to allow them." :
                         T.push_state == 4 ? "On iPhone and iPad (iOS 16.4 or later), notifications come only to Play on the Home Screen. Tap Share, then Add to Home Screen, and open Play from there." :
                         T.push_state == 0 ? "This browser can't receive notifications from Play." : "Asking the browser" TX_ELLIPSIS;
        int pressed = -1;
        ui_seg seg[1];
        y += section("Notifications", x, y, iw);
        y += ui_para(st, x, y, iw, 14.5f * s, 400, UI_INK, 1) + 8 * s;
        if (T.push_state == 1) {
            if (ui_button(ui_id("set", 4), x, y, 230 * s, 42 * s, "Turn on for this device", UI_PRIMARY, !T.push_busy)) {
                char k[24];
                kinds_text(k, sizeof k);
                T.push_busy = 1; T.push_msg[0] = 0;
                pf_push_on(k);
            }
            y += 50 * s;
        } else if (T.push_state == 2) {
            if (ui_button(ui_id("set", 5), x, y, 230 * s, 42 * s, "Turn off for this device", UI_PLAIN, !T.push_busy)) {
                T.push_busy = 1; T.push_msg[0] = 0;
                pf_push_off();
            }
            y += 50 * s;
        }
        if (T.push_state >= 1 && T.push_state <= 3) {
            for (i = 0; i < 3; i++) {
                if (ui_check(ui_id("setk", i), x, y, iw, KIND_TEXT[i], T.kinds[i])) T.kinds[i] = !T.kinds[i];
                y += 36 * s;
            }
        }
        seg[0].text = "How notifications work, and how to turn them on in each browser"; seg[0].link = ui_id("set", 6);
        seg[0].color = UI_ACCENT2; seg[0].weight = 400;
        y += ui_rich(seg, 1, x, y + 4 * s, iw, 14 * s, 1, &pressed) + 8 * s;
        if (pressed == 0) T.help = 1;
        if (T.push_msg[0]) y += ui_para(T.push_msg, x, y, iw, 14.5f * s, 400, T.push_good ? UI_OK : UI_DANGER, 1) + 6 * s;
        y += 6 * s;
    }
    if (A.me[0]) {
        y += section("Backgammon", x, y, iw);
        y += ui_para("Choose which side your home board is on. Your account keeps the choice, here and on the classic pages.", x, y, iw, 13.5f * s, 400, UI_MUTED, 1) + 6 * s;
        if (ui_button(ui_id("set", 7), x, y, 150 * s, 40 * s, "On the right", !T.left ? UI_ON : UI_PLAIN, 1)) T.left = 0;
        if (ui_button(ui_id("set", 8), x + 158 * s, y, 150 * s, 40 * s, "On the left", T.left ? UI_ON : UI_PLAIN, 1)) T.left = 1;
        y += 54 * s;
        y += section("Grid Words colors", x, y, iw);
        y += ui_para("Your account keeps these colors, here and on the classic pages. The squares keep their names (3W, 2W, 3L, 2L) whatever the colors.", x, y, iw, 13.5f * s, 400, UI_MUTED, 1) + 8 * s;
        y += colors(PAL_GW, x, y, iw) + 8 * s;
        y += section("Rummy Tile colors", x, y, iw);
        y += ui_para("Your account keeps these colors. Each number is drawn in its tile's color. If the colors are hard to tell apart, try Color-blind safe or High contrast.", x, y, iw, 13.5f * s, 400, UI_MUTED, 1) + 8 * s;
        y += colors(PAL_RT, x, y, iw) + 8 * s;
        y += safety_settings(x, y, iw, 1) + 8 * s;
        if (!A.auth_none) {
            y += section("Your account", x, y, iw);
            if (ui_button(ui_id("set", 9), x, y, 200 * s, 42 * s, "Change the password", UI_PLAIN, 1)) { T.up = 0; auth_change_password(); }
            y += 50 * s;
        }
    }
    if (A.terms[0]) {
        if (ui_link(ui_id("set", 12), x, y + 12 * s, "Terms and privacy", 14.5f * s)) app_show_terms();
        if (ui_link(ui_id("set", 13), x + gx_measure("Terms and privacy", 14.5f * s, 600) + 20 * s, y + 12 * s, "The page on the web", 14.5f * s)) pf_open_url(A.terms);
        y += 34 * s;
    }
    if (T.msg[0]) y += ui_para(T.msg, x, y, iw, 14.5f * s, 400, UI_DANGER, 1);
    {
        float c = y - (in.y + off);
        if (c != T.content) { T.content = c; pf_redraw(); }
    }
    ui_scroll_end();
    if (ui_button(ui_id("set", 10), in.x + in.w - 220 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "Close", UI_PLAIN, 1)) closed = 1;
    if (ui_button(ui_id("set", 11), in.x + in.w - 110 * s, in.y + in.h - 44 * s, 110 * s, 44 * s, "Save", UI_PRIMARY, 1)) { ui_modal_end(); save(); return; }
    ui_modal_end();
    if (closed) { T.up = 0; pf_redraw(); return; }
    if (T.help) draw_help();
}
