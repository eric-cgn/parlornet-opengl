/* Tests of the program around the games, through the test platform: the string helpers, the readers of the
 * server's lists, the colors, and what Play asks of a parlor when it connects and signs in. */
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/str.h"
#include "../core/lists.h"
#include "../core/pal.h"
#include "../core/app.h"
#include "../core/pn_proto.h"
#include "../core/ui.h"
#include "../core/game.h"
#include "null_gl.h"
#include "null_platform.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void feed(const char *s) { pn_conn_bytes(s, (int)strlen(s)); }
static int sent(const char *line) { int i; for (i = 0; i < np_nsent; i++) if (!strcmp(np_sent[i], line)) return i + 1; return 0; }

static void strings(void) {
    char b[64];
    s_words w;
    s_fmt(b, sizeof b, "%s has %d %c", "ann", -12, 'x');
    CHECK(!strcmp(b, "ann has -12 x"));
    s_fmt(b, 8, "%s", "a long line");
    CHECK(!strcmp(b, "a long "));
    s_split(&w, "TAB 4 reversi/1 standard");
    CHECK(w.n == 4 && !strcmp(w.w[2], "reversi/1") && !strcmp(s_word(&w, 9), ""));
    s_rest(&w, 1, b, sizeof b);
    CHECK(!strcmp(b, "4 reversi/1 standard"));
    CHECK(s_ieq("Ann", "aNN") && !s_ieq("ann", "anne"));
}

static void lists(void) {
    lst_table t;
    char v[120];
    CHECK(lst_parse_table("TAB 4 reversi/1 standard 1/2 open ann,- turn=86400 bot=0 vis=private", &t));
    CHECK(!strcmp(t.id, "4") && t.filled == 1 && t.seats == 2 && !strcmp(t.seated[0], "ann") && !strcmp(t.seated[1], "-"));
    CHECK(t.turn == 86400 && t.bot[0] && t.nbots == 1 && !t.pub);
    lst_via("ParlorNet Play in Firefox 132", "macOS", v, sizeof v);
    CHECK(!strcmp(v, "with ParlorNet Play in Firefox 132 on macOS"));
    lst_via("Outland Gateway 1.0", "Macintosh", v, sizeof v);
    CHECK(!strcmp(v, "with the Outland Gateway 1.0 on a Macintosh"));
    lst_via("", "Apple IIe", v, sizeof v);
    CHECK(!strcmp(v, "on an Apple IIe"));
    lst_via("", "iMac G3", v, sizeof v);
    CHECK(!strcmp(v, "on an iMac G3"));
    CHECK(lst_client("CLIENT 1 with GameMaster 1.0 on a Macintosh Plus", v, sizeof v) == 1 && !strcmp(v, "with GameMaster 1.0 on a Macintosh Plus"));
    CHECK(lst_client("CLIENT 1", v, sizeof v) == -1);
}

static void colors(void) {
    const gw_pal *g;
    unsigned base[PAL_ELEMENTS];
    char v[96];
    pal_gw_set("custom:000000,e07b00,f5d22e,7b3aa8,c9b6f5,fafafa,15181c");
    g = pal_gw();
    CHECK(g->board == 0 && g->tw == 0xe07b00 && g->letter == 0x15181c);
    CHECK(g->grid == pal_mix(0, 0xffffff, 0.16f));      /* a dark board: a lighter grid */
    CHECK(g->label_tw == 0x15181c && g->label_tl == 0xffffff);
    pal_base(PAL_GW, base);
    pal_encode(PAL_GW, base, v, sizeof v);
    CHECK(!strcmp(v, "custom:000000,e07b00,f5d22e,7b3aa8,c9b6f5,fafafa,15181c"));
    pal_gw_set("nonsense");                             /* a value that is not understood: the default */
    CHECK(pal_gw()->board == 0x2f343b);
    pn_fetched(100, "{\"default\": \"slate\", \"presets\": [{\"id\": \"slate\", \"name\": \"Slate\", \"colours\": {\"board\": \"#2f343b\", "
               "\"tw\": \"#e07b00\", \"dw\": \"#f5d22e\", \"tl\": \"#7b3aa8\", \"dl\": \"#c9b6f5\", \"tile\": \"#fafafa\", \"letter\": \"#15181c\"}}, "
               "{\"id\": \"mono\", \"name\": \"Grayscale\", \"colours\": {\"board\": \"#ffffff\", \"tw\": \"#4d4d4d\", \"dw\": \"#969696\", "
               "\"tl\": \"#737373\", \"dl\": \"#c8c8c8\", \"tile\": \"#1a1a1a\", \"letter\": \"#ffffff\"}}], \"names\": {\"tw\": \"Triple word\"}}", 0x7fff);
    CHECK(pal_presets(PAL_GW) == 2 && !strcmp(pal_preset_name(PAL_GW, 1), "Grayscale"));
    pal_gw_set("mono");
    CHECK(pal_gw()->board == 0xffffff && pal_gw()->tile == 0x1a1a1a);
    pal_base(PAL_GW, base);
    pal_encode(PAL_GW, base, v, sizeof v);
    CHECK(!strcmp(v, "mono"));
}

/* Connecting: CLI and MOTD go first, and SES only after their replies, since the Play extension answers SES
 * itself, ahead of the core's replies. */
static void plain_link(void);
static void connecting(void) {
    np_feats = PF_SESSION | PF_LINKS;
    strcpy(np_classic, "http://example.test:6500/");
    strcpy(np_terms, "http://example.test:6500/terms.htm");
    np_nsent = 0;
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    CHECK(sent("CLI PROG ParlorNet Play") && sent("MOTD"));
    CHECK(!strcmp(A.terms, "http://example.test:6500/terms.htm"));
    CHECK(!sent("SES"));
    feed("OK\nMOTD Hello.\nOK\n");
    CHECK(sent("SES") > sent("MOTD"));
    CHECK(!strcmp(A.motd, "Hello.") && A.server[0] == 't');
    feed("ERR NOSESSION no session to resume\n");
    CHECK(A.screen == SC_SIGNIN);
    /* the password typed with the name answers the server's question for it */
    np_nsent = 0;
    pn_cred_submit("ann", "Swordfish 1997");
    CHECK(sent("USER ann"));
    feed("ASK password Password secret cred\n");
    CHECK(sent("AUT password Swordfish 1997"));
    feed("HND abc\nOK -\n");
    CHECK(!strcmp(A.me, "ann") && sent("GAM") && sent("PRF GET gwcolors"));
    feed("GAM reversi/1 standard Reversi 2 2\nOK\nOK\nPRF bghome left\nOK\nOK\nTIM 5 2026-11-24T21:05:33Z left=unl\nOK\nOK\n");
    CHECK(A.ngam == 1 && !strcmp(app_game_name("reversi/1"), "Reversi") && A.bg_left);
    CHECK(A.screen == SC_LOBBY);
    {
        char t[32];
        app_ago("2026-11-24T21:00:33Z", t, sizeof t);
        CHECK(!strcmp(t, "5 min ago"));
        app_ago("2026-10-02T10:00:00Z", t, sizeof t);
        CHECK(!strcmp(t, "Oct 2"));
        app_secs(86400, t, sizeof t);
        CHECK(!strcmp(t, "1d 0h"));
        app_secs(65, t, sizeof t);
        CHECK(!strcmp(t, "1:05"));
    }
    pn_frame();
    CHECK(gl_errors == 0);
}

/* The link to the plain web pages is the first thing a screen reader hears and the first thing the keyboard
 * reaches, and it opens the server's web site. */
static void plain_link(void) {
    int id = ui_id("plain", 1);
    char want[80];
    s_fmt(want, sizeof want, "%d l Use the plain web pages\n", id);
    pn_frame();
    CHECK(!strncmp(np_mirror, want, strlen(want)));
    np_url[0] = 0;
    pn_key(PN_K_TAB, 0, 0);
    pn_frame();
    CHECK(ui_focused() == id);
    pn_key(PN_K_ENTER, 0, 0);
    pn_frame();
    CHECK(!strcmp(np_url, "http://example.test:6500/welcome.htm"));
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
}

/* A Backgammon table: Enter rolls at the start of a turn, never ends a turn while a step is left, and is Done once
 * nothing is left to play. */
static const char *VIEW_ROLL = "V 7 4\nP 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nCA 1 0\nOK\n";
static const char *VIEW_MOVE = "V 7 5\nP 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ move\nD 5 2\nDR 5 2\nM 13-8\nM 13-11\nOK\n";
static const char *VIEW_DONE = "V 7 7\nP 1 -2 0 0 0 1 5 0 3 0 0 0 0 -4 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ move\nDR 5 2\nOK\n";
static void table(void) {
    feed("OK\nOK\nOK\nOK\nOK\n");        /* the lobby's lists: tables, invitations, who is online, turns, scores */
    CHECK(pn_proto_waiting() == 0);
    /* the message of the day, which opened when it came, is closed first */
    CHECK(app_modal_open());
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(!app_modal_open());
    plain_link();
    np_now = 100000;
    np_nsent = 0;
    app_go("#/table/7");
    CHECK(sent("LST"));
    feed("TAB 7 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");
    CHECK(sent("VUE 7 GMTC") && !sent("SEE 7"));
    feed(VIEW_ROLL);
    CHECK(sent("SIN 7 0"));
    feed("OK\n");
    CHECK(sent("NOTE 7") && sent("TRN 7 0"));
    feed("OK\nOK\n");                      /* no notes, no turns */
    CHECK(pn_proto_waiting() == 0);
    pn_frame();
    np_nsent = 0;
    pn_key(PN_K_ENTER, 0, 0);
    CHECK(sent("MOV 7 roll"));
    feed("EVT 7 5 ROLL 0 5 2\nOK\n");
    feed(VIEW_MOVE);
    pn_frame();
    /* a step is left: Enter does nothing final, and with no checker picked it moves nothing either */
    np_nsent = 0;
    pn_key(PN_K_ENTER, 0, 0);
    pn_key(' ', 0, 0);
    CHECK(np_nsent == 0);
    /* the arrows pick a checker and Enter picks it up, Enter moves it */
    pn_key(PN_K_RIGHT, 0, 0);
    pn_key(PN_K_ENTER, 0, 0);
    pn_key(PN_K_ENTER, 0, 0);
    CHECK(sent("MOV 7 13-8"));
    feed("EVT 7 6 STEP 0 13 8\nOK done\n");
    feed(VIEW_DONE);
    pn_frame();
    np_nsent = 0;
    pn_key(PN_K_ENTER, 0, 0);
    CHECK(sent("END 7"));
    feed("EVT 7 8 TURN 1\nOK\n");
    feed("V 7 8\nW 1\nQ roll\nOK\n");
    CHECK(gl_errors == 0);
}

/* The chat window: a line that starts with a slash is a command, which the server runs and answers to this player
 * alone, and the Report button starts a /report line. */
static int press(const char *label) {
    const char *p = np_mirror;
    size_t n = strlen(label);
    pn_frame();
    while (*p) {
        int id = 0;
        char kind = 0;
        const char *e = strchr(p, '\n');
        if (sscanf(p, "%d %c", &id, &kind) == 2 && e && (size_t)(e - p) > n && !strncmp(e - n, label, n) && *(e - n - 1) == ' ') {
            pn_mirror(id, 1);
            pn_frame();
            return 1;
        }
        if (!e) break;
        p = e + 1;
    }
    return 0;
}
static void chat_commands(void) {
    while (pn_proto_waiting()) feed("OK\n");
    pn_frame();
    CHECK(press("Table talk"));
    pn_frame();
    np_nsent = 0;
    CHECK(press("Report"));
    pn_text("/report he was rude", 19);
    pn_key(PN_K_ENTER, 0, 1);
    pn_frame();
    CHECK(sent("CMD 7 /report he was rude") && !sent("CHT 7 /report he was rude"));
    feed("INF Your report was sent.\nOK\n");
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    /* a plain line is said, and a slash line is run */
    np_nsent = 0;
    pn_text("/resign", 7);
    pn_key(PN_K_ENTER, 0, 1);
    pn_frame();
    CHECK(sent("CMD 7 /resign"));
    feed("DLG resign 7\nINF Resign this game? bot wins. Leaving the table never resigns.\nOK\n");
    pn_frame();
    CHECK(app_modal_open());
    np_nsent = 0;
    CHECK(press("Yes"));
    CHECK(sent("CMD 7 YES /resign"));
    while (pn_proto_waiting()) feed("OK\n");
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(gl_errors == 0);
}

/* A column of checkers that holds more than it draws shows a number on the last one drawn: the checkers that one
 * stands for. A column that fits shows none, and the number is never the whole count and never 1. */
static void stack_numbers(void) {
    int n, bar;
    for (bar = 0; bar < 2; bar++) {
        int fits = 0;
        for (n = 1; n <= 15; n++) {
            int num = bg_stack_number(n, bar);
            if (!num) { fits = n; continue; }
            CHECK(n > fits && num >= 2 && num < n);
        }
        CHECK(fits >= 5);
    }
    CHECK(bg_stack_number(5, 0) == 0 && bg_stack_number(9, 0) == 0);     /* fits, even tightly: no number */
    CHECK(bg_stack_number(10, 0) == 2);                                   /* just over: the last checker stands for itself and one */
    CHECK(bg_stack_number(13, 0) == 5);                                   /* nine fit, so nine are drawn and the last stands for five */
    CHECK(bg_stack_number(15, 0) == 7);
    CHECK(bg_stack_number(8, 1) == 0 && bg_stack_number(9, 1) == 2);      /* the bar has a little less room */
}

/* A table of a game Play has no board for: it says so, and asks for no view's moves */
static void coming_soon(void) {
    CHECK(pn_proto_waiting() == 0);
    np_nsent = 0;
    app_go("#/table/3");
    feed("TAB 3 checkers/1 american 1/2 open bot,- turn=86400 bot=0\nOK\n");
    CHECK(sent("SEE 3"));
    feed("V 3 1\nS Waiting for players\nOK\n");
    CHECK(!sent("SIN 3 0"));
    pn_frame();
    CHECK(gl_errors == 0);
}

int main(void) {
    strings();
    lists();
    colors();
    connecting();
    table();
    chat_commands();
    stack_numbers();
    coming_soon();
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("ok\n");
    return 0;
}
