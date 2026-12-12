/* ParlorNet Play's core: a player's profile (PROFILE), in a window over whatever is open, so a table stays open under
 * it. It shows the machine the player prefers, their score, the games they played to the end at public tables, the
 * programs and machines they played with, and their latest public turns (FEED 5 name). On your own profile a field
 * sets your preferred machine (PROFILE SET machine). The address #/player/NAME opens it over the lobby. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"
#include "app.h"
#include "lists.h"

static struct {
    int up, gen, loaded, busy, good;
    char name[16], state[160], msg[120];
    lst_profile p;
    lst_turn recent[5];
    int nrecent;
    ui_field_t pref;
    float content;
} F;

static void on_feed(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != F.gen) return;
    F.nrecent = pn_ok(r) ? lst_parse_turns(r, F.recent, 5) : 0;
}
static void on_pfl(void *ctx, const pn_reply *r) {
    char line[40];
    if (UNGEN(ctx) != F.gen) return;
    if (!pn_ok(r)) {
        if (pn_err_is(r->final, "NOPLAYER")) s_fmt(F.state, sizeof F.state, "There is no player named %s.", F.name);
        else if (pn_err_is(r->final, "UNKNOWN") || pn_err_is(r->final, "SYNTAX")) s_cpy(F.state, "This server does not keep profiles.", sizeof F.state);
        else pn_err_text(r->final, F.state, sizeof F.state);
        return;
    }
    lst_parse_profile(r, &F.p);
    if (F.p.name[0]) s_cpy(F.name, F.p.name, sizeof F.name);
    F.loaded = 1;
    F.state[0] = 0;
    F.pref.max = 40;
    if (s_ieq(F.name, A.me)) ui_field_set(&F.pref, F.p.pref);
    s_fmt(line, sizeof line, "FEED\t5\t%s", F.name);
    pn_req(line, on_feed, GEN(F.gen));
}

void profile_open(const char *name, const char *saved) {
    char line[32];
    F.gen++;
    F.up = 1; F.loaded = 0; F.nrecent = 0; F.busy = 0;
    s_cpy(F.name, name, sizeof F.name);
    s_cpy(F.state, "Loading" TX_ELLIPSIS, sizeof F.state);
    s_cpy(F.msg, saved ? saved : "", sizeof F.msg);
    F.good = saved != 0;
    s_fmt(line, sizeof line, "PROFILE\t%s", name);
    pn_req(line, on_pfl, GEN(F.gen));
    if (A.me[0]) app_ignores_ask();
    ui_focus(0);
    pf_redraw();
}
int profile_is_open(void) { return F.up; }

static void close_it(void) {
    char r[64];
    F.up = 0;
    if (pf_has(PF_ROUTE)) { pf_route_get(r, sizeof r); if (s_starts(r, "#/player/")) app_mark("#/lobby", 1); }
    pf_redraw();
}

static void on_saved(void *ctx, const pn_reply *r) {
    if (UNGEN(ctx) != F.gen) return;
    F.busy = 0;
    if (!pn_ok(r)) { pn_err_text(r->final, F.msg, sizeof F.msg); F.good = 0; return; }
    profile_open(A.me, F.pref.text[0] ? "Saved." : "Cleared.");
}
static void save_pref(void) {
    char clean[48], line[80];
    int i, o = 0, sp = 0;
    pn_clean(F.pref.text, clean, sizeof clean);
    /* runs of spaces become one, none at the ends, at most 40 characters */
    for (i = 0; clean[i] && o < 40; i++) {
        if (clean[i] == ' ') { sp = o > 0; continue; }
        if (sp) { clean[o++] = ' '; sp = 0; if (o >= 40) break; }
        clean[o++] = clean[i];
    }
    clean[o] = 0;
    s_fmt(line, sizeof line, o ? "PROFILE\tSET\tmachine\t%s" : "PROFILE\tSET\tmachine\t ", clean);
    F.busy = 1;
    pn_req(line, on_saved, GEN(F.gen));
}

static float counts(const char *title, const lst_count *c, int n, const char *unit, int games, float x, float y, float w, int draw) {
    float s = ui_scale(), y0 = y;
    int i;
    if (draw) gx_text(title, x, y + 8 * s, 14 * s, 600, UI_MUTED, 1, GX_LEFT);
    y += 22 * s;
    if (!n) { if (draw) gx_text("None.", x, y + 12 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT); return y + 26 * s - y0; }
    for (i = 0; i < n; i++) {
        char num[32];
        const char *t = games ? app_game_name(c[i].text) : c[i].text;
        float nw, th;
        s_fmt(num, sizeof num, "%d %s%s", c[i].n, unit, c[i].n == 1 ? "" : "s");
        nw = gx_measure(num, 13 * s, 400);
        /* a long name wraps beside its count */
        th = ui_para(t, 0, 0, w - nw - 10 * s, 14.5f * s, 400, UI_INK, 0);
        if (draw) {
            if (i) gx_fill(x, y, w, 1 * s, 0x2a3139, 1, 0);
            ui_para(t, x, y + 5 * s, w - nw - 10 * s, 14.5f * s, 400, UI_INK, 1);
            gx_text(num, x + w, y + 15 * s, 13 * s, 400, UI_MUTED, 1, GX_RIGHT);
        }
        y += th + 10 * s;
    }
    return y - y0;
}

void profile_draw(void) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), w = W < 704 * s ? W - 24 * s : 680 * s, mh = H - 48 * s, x, y, off, iw;
    int closed = 0, mine = A.me[0] && s_ieq(F.name, A.me);
    ui_rect in;
    if (mh > F.content + 130 * s) mh = F.content + 130 * s;
    in = ui_modal_begin(ui_id("pfl", 0), w, mh, F.name, &closed);
    x = in.x; iw = in.w;
    off = ui_scroll_begin(ui_id("pfl", 1), in.x - 4 * s, in.y, in.w + 8 * s, in.h - 56 * s, F.content);
    y = in.y + off;
    gx_text("PLAYER", x, y + 6 * s, 11.5f * s, 600, UI_MUTED, 1, GX_LEFT);
    y += 20 * s;
    if (A.me[0] && !mine) {
        /* what a player may do about another: ignore, and report, which tells the operator and nobody else */
        char lab[40];
        float bw = 190 * s;
        int ig = app_ignored(F.name);
        s_fmt(lab, sizeof lab, ig ? "Stop ignoring %s" : "Ignore %s", F.name);
        if (ui_button(ui_id("pfl", 7), x, y, bw, 38 * s, lab, UI_PLAIN, 1)) app_ignore_set(F.name, !ig);
        if (ui_button(ui_id("pfl", 8), x + bw + 8 * s, y, 110 * s, 38 * s, "Report", UI_PLAIN, 1)) app_report_open(F.name, A.screen == SC_TABLE ? table_id() : "-");
        y += 46 * s;
    }
    if (!F.loaded) y += ui_para(F.state, x, y, iw, 16 * s, 400, UI_INK, 1);
    else {
        ui_seg seg[6];
        char words[160], rank[64];
        int n = 0;
        if (F.p.pref[0]) {
            seg[0].text = "Preferred machine: "; seg[0].link = 0; seg[0].color = 0; seg[0].weight = 400;
            seg[1].text = F.p.pref; seg[1].link = 0; seg[1].color = UI_ACCENT2; seg[1].weight = 700;
            y += ui_rich(seg, 2, x, y, iw, 16 * s, 1, 0) + 6 * s;
        } else y += ui_para(mine ? "You have not named a preferred machine." : "This player has not named a preferred machine.", x, y, iw, 16 * s, 400, UI_INK, 1) + 6 * s;
        if (F.p.has_score) {
            lst_score *c = &F.p.score;
            int pressed = -1;
            s_fmt(words, sizeof words, "%d %s (%d %s, %d %s, %d %s, %d resigned)", c->points, c->points == 1 ? "point" : "points",
                  c->wins, c->wins == 1 ? "win" : "wins", c->draws, c->draws == 1 ? "draw" : "draws",
                  c->losses, c->losses == 1 ? "loss" : "losses", c->resigns);
            seg[n].text = "Score: "; seg[n].link = 0; seg[n].color = 0; seg[n].weight = 400; n++;
            seg[n].text = words; seg[n].link = 0; seg[n].color = UI_ACCENT2; seg[n].weight = 700; n++;
            if (c->rank) s_fmt(rank, sizeof rank, ", number %d on the ", c->rank); else s_cpy(rank, ". See the ", sizeof rank);
            seg[n].text = rank; seg[n].link = 0; seg[n].color = 0; seg[n].weight = 400; n++;
            seg[n].text = "leaderboard"; seg[n].link = ui_id("pfl", 2); seg[n].color = UI_ACCENT2; seg[n].weight = 400; n++;
            seg[n].text = "."; seg[n].link = 0; seg[n].color = 0; seg[n].weight = 400; n++;
            y += ui_rich(seg, n, x, y, iw, 16 * s, 1, &pressed) + 6 * s;
            if (pressed == 3) { close_it(); app_go("#/scores"); }
        }
        if (mine) {
            gx_text("Your preferred machine", x, y + 10 * s, 14 * s, 400, UI_MUTED, 1, GX_LEFT);
            y += 24 * s;
            if (ui_field(ui_id("pfl", 3), x, y, iw - 100 * s, 42 * s, &F.pref, "Macintosh SE/30", "Your preferred machine")) save_pref();
            if (ui_button(ui_id("pfl", 4), x + iw - 90 * s, y, 90 * s, 42 * s, "Save", UI_PRIMARY, !F.busy)) save_pref();
            y += 46 * s;
            y += ui_para("Use up to 40 letters, digits and signs. Every player can see it. Save the field empty to clear it.", x, y, iw, 13 * s, 400, UI_MUTED, 1) + 4 * s;
        }
        if (F.msg[0]) y += ui_para(F.msg, x, y, iw, 15 * s, 400, F.good ? UI_OK : UI_DANGER, 1) + 4 * s;
        y += 8 * s;
        {
            /* three lists side by side where they fit, else one under another */
            int cols = iw >= 540 * s ? 3 : iw >= 360 * s ? 2 : 1, i;
            float cw = (iw - (cols - 1) * 18 * s) / cols, hs[3], row = 0;
            hs[0] = counts("Games played", F.p.games, F.p.ngames, "game", 1, 0, 0, cw, 0);
            hs[1] = counts("Programs", F.p.progs, F.p.nprogs, "turn", 0, 0, 0, cw, 0);
            hs[2] = counts("Machines", F.p.machs, F.p.nmachs, "turn", 0, 0, 0, cw, 0);
            for (i = 0; i < 3; i++) {
                int c = i % cols;
                float cx = x + c * (cw + 18 * s);
                if (c == 0 && i) { y += row + 10 * s; row = 0; }
                if (i == 0) counts("Games played", F.p.games, F.p.ngames, "game", 1, cx, y, cw, 1);
                if (i == 1) counts("Programs", F.p.progs, F.p.nprogs, "turn", 0, cx, y, cw, 1);
                if (i == 2) counts("Machines", F.p.machs, F.p.nmachs, "turn", 0, cx, y, cw, 1);
                if (hs[i] > row) row = hs[i];
            }
            y += row + 8 * s;
        }
        y += ui_para("These count games played to the end and turns played at public tables. Each player's program reports its own name and machine.", x, y, iw, 13 * s, 400, UI_MUTED, 1) + 8 * s;
        if (F.nrecent) {
            int i;
            gx_text("Recent turns", x, y + 10 * s, 14 * s, 600, UI_MUTED, 1, GX_LEFT);
            y += 26 * s;
            for (i = 0; i < F.nrecent; i++) {
                char what[200], via[120], when[40];
                ui_seg seg2[2];
                lst_via(F.recent[i].prog, F.recent[i].mach, via, sizeof via);
                {
                    const char *key = app_game_of_table(F.recent[i].tid);
                    s_fmt(what, sizeof what, " %s%s%s%s%s", F.recent[i].move[0] ? F.recent[i].move : "played a turn", key[0] ? " in " : "", key[0] ? app_game_name(key) : "", via[0] ? " " : "", via);
                }
                seg2[0].text = F.recent[i].name; seg2[0].link = 0; seg2[0].color = 0; seg2[0].weight = 600;
                seg2[1].text = what; seg2[1].link = 0; seg2[1].color = 0; seg2[1].weight = 400;
                if (i) gx_fill(x, y, iw, 1 * s, 0x2a3139, 1, 0);
                y += 6 * s + ui_rich(seg2, 2, x, y + 6 * s, iw, 14 * s, 1, 0);
                app_ago(F.recent[i].at, when, sizeof when);
                {
                    char at[64];
                    int pressed = -1;
                    ui_seg seg3[2];
                    s_fmt(at, sizeof at, "%s%s", when, when[0] ? " at " : "");
                    seg3[0].text = at; seg3[0].link = 0; seg3[0].color = UI_MUTED; seg3[0].weight = 400;
                    s_fmt(what, sizeof what, "table %s", F.recent[i].tid);
                    seg3[1].text = what; seg3[1].link = ui_id("pflat", i); seg3[1].color = UI_MUTED; seg3[1].weight = 400;
                    y += ui_rich(seg3, 2, x, y, iw, 12.5f * s, 1, &pressed) + 4 * s;
                    if (pressed == 1) { char r[32]; s_fmt(r, sizeof r, "#/table/%s", F.recent[i].tid); close_it(); app_go(r); }
                }
            }
        }
    }
    {
        float c = y - (in.y + off);
        if (c != F.content) { F.content = c; pf_redraw(); }
    }
    ui_scroll_end();
    if (ui_button(ui_id("pfl", 5), in.x + in.w - 100 * s, in.y + in.h - 44 * s, 100 * s, 44 * s, "Close", UI_PLAIN, 1)) closed = 1;
    ui_modal_end();
    if (closed) close_it();
}
