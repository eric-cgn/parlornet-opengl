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
#include "../core/gfx.h"
#include "null_gl.h"
#include "null_platform.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static int press(const char *label);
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
    CHECK(sent("CAN text,secret,yn,info,more") == 1);     /* first: what the sign-in steps may be */
    CHECK(sent("CLI PROG ParlorNet Play") && sent("MOTD"));
    CHECK(!strcmp(A.terms, "http://example.test:6500/terms.htm"));
    CHECK(!sent("SES"));
    feed("OK\nOK\nMOTD Hello.\nOK\n");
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
    /* a frame counts what it drew: calls, vertices, triangles, an estimate of the pixels, and the textures held */
    {
        const gx_stats *g = gx_stats_last();
        char t[160];
        CHECK(g->calls > 5 && g->verts > g->tris && g->tris > 0 && g->px > 1000 && g->tex_bytes > 0);
        CHECK(pn_stats(t, sizeof t) > 20 && strstr(t, "calls") && strstr(t, "fill"));
    }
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

/* The agreement question at sign-up: a text question with its explanation in lines of their own, kept when the server asks
 * again, and the terms read through "show" in a window that scrolls. */
static void agreement(void) {
    const char *lines = "13 or older and agree\nto the terms and privacy statement.\nYou can read them at:\nhttps://games.example.org/terms.htm";
    while (pn_proto_waiting()) feed("OK\n");
    A.me[0] = 0;
    signin_show("", 0);
    pn_frame();
    np_nsent = 0;
    pn_cred_submit("cy", "Swordfish 1997");
    CHECK(sent("USER cy"));
    feed("INF You must be 13 or older and agree\nINF to the terms and privacy statement.\nINF You can read them at:\nINF https://games.example.org/terms.htm\nASK agree Type_yes_to_agree,_or_show\n");
    pn_frame();
    CHECK(strstr(auth_info(), lines) != 0);                 /* each INF line stays a line of its own */
    /* a wrong answer is asked again, and a question that comes with no lines keeps the ones it had */
    np_nsent = 0;
    CHECK(press("Type yes to agree, or show"));
    pn_text("maybe", 5);
    CHECK(press("Continue"));
    CHECK(sent("AUT agree maybe"));
    feed("ASK agree Type_yes_to_agree,_or_show\n");
    pn_frame();
    CHECK(strstr(auth_info(), lines) != 0);
    /* the terms are read through show, in a window that scrolls, and the question is still there after it */
    np_nsent = 0;
    CHECK(press("Read the terms"));
    CHECK(sent("AUT agree show"));
    feed("TXT Terms of use\nTXT\nTXT This server keeps sign-up emails.\nINF You must be 13 or older and agree\nINF to the terms and privacy statement.\nASK agree Type_yes_to_agree,_or_show\n");
    pn_frame();
    CHECK(app_text_is_open());
    pn_key(PN_K_ESC, 0, 0);                              /* the typing in the question's box, then the window */
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    pn_frame();
    CHECK(!app_text_is_open());
    CHECK(strstr(auth_info(), "13 or older and agree\nto the terms and privacy statement.") != 0);
    CHECK(gl_errors == 0);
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
    CHECK(sent("CHL"));
    feed("CHL MODE open\nOK 0\n");              /* what players may say, asked for at every table */
    CHECK(sent("VUE 7 GMTC") && !sent("SEE 7"));
    feed(VIEW_ROLL);
    CHECK(sent("SIN 7 0"));
    feed("OK\n");
    CHECK(sent("NOTE 7") && sent("TRN 7 0"));
    /* the history is read: the table and its view are asked for again, in case it changed while it opened */
    feed("TAB 7 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");
    feed(VIEW_ROLL);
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
    np_now += 2000;                        /* the step's checker lands, and the view that waited for it is taken */
    pn_frame();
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
    CHECK(press("Say something"));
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

/* A table that fills while it opens: the first reading says it is open, and the history that follows says the bot
 * sat down and the game started. The screen asks the table again, follows it, and never offers the bot to a table
 * that is not open. */
static int count_sent(const char *line) { int i, n = 0; for (i = 0; i < np_nsent; i++) if (!strcmp(np_sent[i], line)) n++; return n; }
static void table_fills_while_opening(void) {
    while (pn_proto_waiting()) feed("OK\n");
    np_nsent = 0;
    app_go("#/table/9");
    feed("TAB 9 backgammon/1 standard 1/2 open ann,- turn=86400 bot=0\nOK\n");
    feed("CHL MODE open\nOK 0\n");
    CHECK(sent("VUE 9 GMTC"));
    feed("V 9 3\nP 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nS Waiting for players\nOK\n");
    CHECK(sent("SIN 9 0") && !tb_started());
    np_nsent = 0;
    feed("EVT 9 1 JOIN 1 bot\nEVT 9 2 START\nOK\n");
    CHECK(count_sent("LST") == 1 && sent("VUE 9 GMTC"));     /* the history changed the table: it is read again */
    feed("TAB 9 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");
    feed("V 9 4\nP 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nS Your move\nCA 1 0\nOK\n");
    np_now += 2000;
    pn_frame();
    pn_frame();
    CHECK(tb_started());
    /* a refusal of an invitation reads the table again, as a waiting table does every second */
    np_nsent = 0;
    pn_timer(T_POLL);
    CHECK(count_sent("LST") == 0);
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}

/* The other player's turn is played back one event after another, the dice first and then each step, and the view
 * that follows waits for the last of them, so the turn never jumps to its result. */
static void opponent_turn(void) {
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(bg_event_ms("STEP 1 24 18", 0) == 480 && bg_event_ms("STEP 0 24 18", 0) == 0);    /* the other player's step takes time, our own none */
    CHECK(bg_event_ms("STEP 1 24 18", 6) < 480 && bg_event_ms("STEP 1 24 18", 12) == 0);    /* a backlog is played faster, then not shown */
    CHECK(bg_event_ms("ROLL 1 3 1", 0) > 1000 && bg_event_ms("ROLL 1 3 1", 9) == 0);
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("SIN 9"));
    feed("EVT 9 10 ROLL 1 3 1\nEVT 9 11 STEP 1 1 4\nEVT 9 12 STEP 1 1 2\nEVT 9 13 TURN 0\nOK\n");
    CHECK(tb_events_waiting() == 4);
    feed("OK\n");                                         /* the turns, asked for first */
    feed("V 9 9\nP 1 -1 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nS Your move\nCA 1 0\nOK\n");
    pn_frame();                                         /* the roll */
    CHECK(tb_events_waiting() == 3 && !tb_my_turn());
    np_now += 600;
    pn_frame();
    CHECK(tb_events_waiting() == 3);                    /* the dice are still tumbling */
    np_now += 700;
    pn_frame();                                         /* the first step */
    CHECK(tb_events_waiting() == 2 && !tb_my_turn());
    np_now += 500;
    pn_frame();                                         /* the second */
    CHECK(tb_events_waiting() == 1 && !tb_my_turn());
    np_now += 500;
    pn_frame();                                         /* the turn passes, and the view that waited is taken */
    CHECK(tb_events_waiting() == 0 && tb_my_turn());
    while (pn_proto_waiting()) feed("OK\n");
    /* the end of the game is announced after the last step is played and the view that follows it is in */
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    feed("EVT 9 14 STEP 1 1 3\nEVT 9 15 END win 1 1 single\nOK\n");
    feed("OK\n");                                         /* the turns */
    feed("TAB 9 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");    /* the end changes the table */
    pn_frame();                                         /* the step */
    CHECK(tb_events_waiting() == 1 && !tb_over());
    np_now += 500;
    pn_frame();                                         /* the end is reached, but the view after it is not in yet */
    CHECK(tb_events_waiting() == 0 && !tb_over());
    feed("V 9 10\nP 1 0 0 -1 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW -\nQ over\nS Game over: bot wins\nOK\n");
    pn_frame();
    pn_frame();
    CHECK(tb_over());
    while (pn_proto_waiting()) feed("OK\n");
    /* Grid Words: the other player's tiles fly in one after another, and a word of seven tiles takes about two
     * seconds at most; our own play does not hold the table, and a backlog is not shown flying */
    {
        const game_def *g = game_for("gridwords/1");
        g->event("PLAY 1 8 8 H FEEDING 12", 0);
        CHECK(g->event_ms("X 8 8 F 9 8 E 10 8 E 11 8 D 12 8 I 13 8 N 14 8 G", 0) == 6 * 150 + 420);
        CHECK(g->event_ms("X 8 8 F 9 8 E 10 8 E 11 8 D 12 8 I 13 8 N 14 8 G", 0) <= 2000);
        CHECK(g->event_ms("X 8 8 F", 3) == 0);
        g->event("PLAY 0 8 8 H FEE 12", 0);
        CHECK(g->event_ms("X 8 8 F 9 8 E 10 8 E", 0) == 0);
    }
    CHECK(gl_errors == 0);
}

/* What players may say: in preset mode the chat offers the server's phrases and no typing, and says one by its
 * number. With chat off there is no chat button. The mode is asked for again at every table. */
static void chat_modes(void) {
    while (pn_proto_waiting()) feed("OK\n");
    np_nsent = 0;
    app_ask_chat();
    CHECK(sent("CHL"));
    feed("CHL MODE preset\nCHL 1 Hello!\nCHL 2 Good luck!\nCHL 3 Your turn.\nOK 3\n");
    CHECK(A.chat_mode == APP_CHAT_PRESET && A.nphr == 3 && !strcmp(A.phr[1], "Good luck!"));
    pn_frame();
    CHECK(press("Table talk"));
    pn_frame();
    CHECK(!press("Say something"));                                  /* no typing box, no keyboard */
    CHECK(press("Say a phrase"));
    pn_frame();
    np_nsent = 0;
    CHECK(press("2. Good luck!"));
    CHECK(sent("CHT 9 2"));
    while (pn_proto_waiting()) feed("OK\n");
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    app_ask_chat();
    feed("CHL MODE off\nOK 0\n");
    pn_frame();
    pn_frame();
    CHECK(A.chat_mode == APP_CHAT_OFF && !press("Table talk") && !press("Table talk, new messages"));
    app_ask_chat();
    feed("CHL MODE open\nOK 0\n");
    pn_frame();
    CHECK(A.chat_mode == APP_CHAT_OPEN && A.nphr == 0 && press("Table talk"));
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}

/* Safety: the report window sends the reason as RPM lines and then RPT, whatever the chat mode, ignoring and the privacy
 * options are asked for and set, a refusal of a chat line is shown to the player, and a long answer to a command opens
 * a window that scrolls. */
static void safety(void) {
    while (pn_proto_waiting()) feed("OK\n");
    /* the report, from the chat window in preset mode */
    A.chat_mode = APP_CHAT_PRESET;
    pn_frame();
    CHECK(press("Table talk"));
    pn_frame();
    CHECK(press("Report"));
    pn_frame();
    CHECK(app_report_is_open());
    CHECK(press("The player this is about"));
    pn_text("bob", 3);
    CHECK(press("What happened"));
    pn_text("he was rude to me all game", 26);
    np_nsent = 0;
    CHECK(press("Send"));
    CHECK(sent("RPM he was rude to me all game") && sent("RPT 9 bob"));
    feed("OK\nOK\n");
    pn_frame();
    pn_key(PN_K_ESC, 0, 0);                              /* ends the typing */
    pn_key(PN_K_ESC, 0, 0);                              /* closes the report */
    pn_frame();
    pn_frame();
    CHECK(!app_report_is_open());
    /* a refused chat line, in open mode */
    A.chat_mode = APP_CHAT_OPEN;
    app_ask_chat();
    feed("CHL MODE open\nOK 0\n");
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    pn_frame();
    if (!press("Say something")) { CHECK(press("Table talk")); pn_frame(); }
    CHECK(press("Say something"));
    pn_text("hello", 5);
    np_nsent = 0;
    pn_key(PN_K_ENTER, 0, 1);
    pn_frame();
    CHECK(sent("CHT 9 hello"));
    feed("ERR MUTED Your chat is turned off.\n");
    pn_frame();
    CHECK(strstr(tb_chat_note(), "chat is turned off") != 0);
    /* a long answer to a command is read in a window that scrolls */
    CHECK(press("Say something"));
    pn_text("/phrases", 8);
    pn_key(PN_K_ENTER, 0, 1);
    pn_frame();
    feed("OK\n");                                         /* what polling asked for first */
    feed("INF 1 Hello!  2 Good luck!  3 Have fun!\nINF 4 Thanks for the game!  5 Your turn.\nINF 6 Take your time.\nOK\n");
    pn_frame();
    CHECK(app_text_is_open());
    pn_key(PN_K_ESC, 0, 0);                              /* the first Escape ends the typing in the chat line */
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    pn_frame();
    CHECK(!app_text_is_open());
    while (pn_proto_waiting()) feed("OK\n");
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    /* ignoring, and the privacy options in Settings */
    np_nsent = 0;
    app_ignore_set("bob", 1);
    CHECK(sent("IGN ADD bob"));
    feed("OK\n");
    CHECK(sent("IGN LST"));
    feed("IGN bob\nOK 1\n");
    CHECK(app_ignored("bob") && !app_ignored("cy"));
    np_nsent = 0;
    settings_open();
    CHECK(sent("PRV") && sent("IGN LST"));
    feed("PRV invites.known off\nPRV stats.hidden off\nOK\n");
    feed("IGN bob\nOK 1\n");
    pn_frame();
    pn_frame();
    np_nsent = 0;
    CHECK(press("Hide my statistics from other players"));
    CHECK(sent("PRV SET stats.hidden on"));
    CHECK(press("Stop ignoring"));
    CHECK(sent("IGN DEL bob"));
    while (pn_proto_waiting()) feed("OK\n");
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(gl_errors == 0);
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
    table_fills_while_opening();
    opponent_turn();
    chat_modes();
    safety();
    stack_numbers();
    coming_soon();
    agreement();
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("ok\n");
    return 0;
}
