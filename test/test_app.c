/* Tests of the program around the games, through the test platform: the string helpers, the readers of the
 * server's lists, the colors, and what Play asks of a parlor when it connects and signs in. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/str.h"
#include "../core/lists.h"
#include "../core/pal.h"
#include "../core/app.h"
#include "../core/pn_proto.h"
#include "../core/ui.h"
#include "../core/confetti.h"
#include "../core/game.h"
#include "../core/gfx.h"
#include "../core/text.h"
#include "null_gl.h"
#include "null_platform.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static int press(const char *label);
/* Text as the server sends it. The fields of a line are written with spaces here and go out as TABs, except for the
 * text a field holds with spaces of its own: the text of an S, INFO or TEXT line, the words of a CLIENT line, the
 * text of an ERROR and of a CHATMODE phrase, and the text of a CHAT event. A line that has a TAB already is sent as it is. */
static int keep_after(const char *l) {
    s_words w;
    s_split_sp(&w, l);
    if (!strcmp(s_word(&w, 0), "S") || !strcmp(s_word(&w, 0), "INFO") || !strcmp(s_word(&w, 0), "TEXT")) return 1;
    if (!strcmp(s_word(&w, 0), "CLIENT") || !strcmp(s_word(&w, 0), "ERROR")) return 2;
    if (!strcmp(s_word(&w, 0), "CHATMODE") && s_isnum(s_word(&w, 1))) return 2;
    if (!strcmp(s_word(&w, 0), "PREF")) return 2;
    if (!strcmp(s_word(&w, 0), "EVENT") && !strcmp(s_word(&w, 3), "CHAT")) return 5;
    return 99;
}
static void tabify(const char *in, char *out) {
    while (*in) {
        const char *e = strchr(in, '\n');
        char line[300];
        int n = e ? (int)(e - in) : (int)strlen(in), k, o = 0, i;
        memcpy(line, in, (size_t)n);
        line[n] = 0;
        if (strchr(line, '\t')) { memcpy(out, line, (size_t)n); o = n; }
        else {
            /* the first word of an S line, say, is cut off from its text at the first space only */
            k = keep_after(line);
            for (i = 0; i < n; i++) {
                if (line[i] == ' ' && k > 0) { out[o++] = '\t'; k--; }
                else out[o++] = line[i];
            }
        }
        out += o;
        in += n;
        if (*in == '\n') { *out++ = '\n'; in++; }
    }
    *out = 0;
}
static void feed(const char *s) {
    static char t[20000];
    tabify(s, t);
    pn_conn_bytes(t, (int)strlen(t));
}
/* a board as the server sends it: the event line that names its lines, and the lines */
static void feed_board(int tid, int seq, const char *body, const char *final) {
    char head[48], rest[4000];
    int n = 0;
    const char *p;
    for (p = body; *p; p++) if (*p == '\n') n++;
    s_fmt(head, sizeof head, "EVENT\t%d\t%d\tBOARD\t%d\n", tid, seq, n);
    feed(head);
    s_fmt(rest, sizeof rest, "%s%s", body, final);
    feed(rest);
}
/* frames at 60 a second until the scroll areas are still: the keys and the wheel move them in eased steps */
static void settle_frames(void) {
    int i;
    for (i = 0; i < 400 && (i < 2 || ui_scroll_moving()); i++) { np_now += 16.7; pn_frame(); }
}

static int sent(const char *line) { int i; for (i = 0; i < np_nsent; i++) if (!strcmp(np_sent[i], line)) return i + 1; return 0; }

static void strings(void) {
    char b[64];
    s_words w;
    s_fmt(b, sizeof b, "%s has %d %c", "ann", -12, 'x');
    CHECK(!strcmp(b, "ann has -12 x"));
    s_fmt(b, 8, "%s", "a long line");
    CHECK(!strcmp(b, "a long "));
    s_split(&w, "TABLE\t4\treversi/1\tstandard");
    CHECK(w.n == 4 && !strcmp(w.w[2], "reversi/1") && !strcmp(s_word(&w, 9), ""));
    s_rest(&w, 1, b, sizeof b);
    CHECK(!strcmp(b, "4 reversi/1 standard"));
    /* a field keeps its spaces, and an empty one is a field */
    s_split(&w, "ASK\tagree\tType yes to agree\t\tsecret");
    CHECK(w.n == 5 && !strcmp(w.w[2], "Type yes to agree") && !strcmp(w.w[3], "") && !strcmp(w.w[4], "secret"));
    s_split_sp(&w, "  from 3  to 4 ");
    CHECK(w.n == 4 && !strcmp(w.w[2], "to"));
    CHECK(s_ieq("Ann", "aNN") && !s_ieq("ann", "anne"));
}

static void lists(void) {
    lst_table t;
    char v[120];
    CHECK(lst_parse_table("TABLE\t4\treversi/1\tstandard\t1/2\topen\tann,-\tturn=86400\tbot=0\tvis=private", &t));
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
    CHECK(lst_client("CLIENT\t1\twith GameMaster 1.0 on a Macintosh Plus", v, sizeof v) == 1 && !strcmp(v, "with GameMaster 1.0 on a Macintosh Plus"));
    CHECK(lst_client("CLIENT\t1", v, sizeof v) == -1);
    {
        /* a reply of TURN events: the record's fields and then its body, and the game is not named */
        const char *lines[6] = {"EVENT\t5\t24\tTURN\t1\tbob\t2026-11-30T14:21:05Z\t3", "MOVE\tsowed pit 5", "PROG\tParlorNet 2.0 C64", "MACH\tCommodore 64",
                                "EVENT\t6\t7\tTURN\t0\tann\t2026-11-30T14:22:05Z\t1", "MOVE\tplayed g5"};
        pn_reply r;
        lst_turn tn[4];
        r.n = 6; r.lines = lines; r.final = "OK\t2";
        CHECK(lst_parse_turns(&r, tn, 4) == 2);
        CHECK(!strcmp(tn[0].tid, "5") && tn[0].seq == 24 && !strcmp(tn[0].name, "bob") && !strcmp(tn[0].move, "sowed pit 5"));
        CHECK(!strcmp(tn[0].prog, "ParlorNet 2.0 C64") && !strcmp(tn[0].mach, "Commodore 64") && !tn[0].key[0]);
        CHECK(!strcmp(tn[1].name, "ann") && !strcmp(tn[1].move, "played g5") && !tn[1].prog[0]);
    }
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

/* Connecting: IDENTIFY and GET motd go first, and SESSION only after their replies, since the Play extension answers
 * SESSION itself, ahead of the core's replies. */
static void plain_link(void);
static void connecting(void) {
    np_feats = PF_SESSION | PF_LINKS;
    strcpy(np_classic, "http://example.test:6500/");
    strcpy(np_terms, "http://example.test:6500/terms.htm");
    np_nsent = 0;
    pn_start();
    feed("PARLORNET/1\ttest\tAUTH=password\tSIGNUP=password\tLABEL=Your word\n");
    CHECK(sent("IDENTIFY\tPROGRAM\tParlorNet Play") == 1);
    CHECK(sent("GET\tmotd") == 2);
    CHECK(!strcmp(A.terms, "http://example.test:6500/terms.htm") && !strcmp(A.cred_label, "Your word"));
    CHECK(!sent("SESSION"));
    feed("OK\nTEXT Hello.\nTEXT     indented   line\nTEXT\nTEXT   +-----+\nOK\n");
    CHECK(sent("SESSION") > sent("GET\tmotd"));
    CHECK(!strcmp(A.motd, "Hello.\n    indented   line\n\n  +-----+") && A.server[0] == 't');     /* the spaces stay where the operator put them */
    feed("ERROR NOSESSION no session to resume\n");
    CHECK(A.screen == SC_SIGNIN);
    /* the password typed with the name answers the server's question for it */
    np_nsent = 0;
    pn_cred_submit("ann", "Swordfish 1997");
    CHECK(sent("SIGNIN\tann\tcaps=tsyim"));
    feed("ASK\tpassword\tPassword\tsecret\tcred\n");
    CHECK(sent("ANSWER\tpassword\tSwordfish 1997"));
    feed("HANDLE abc\nOK -\n");
    CHECK(!strcmp(A.me, "ann") && sent("GAMES") && sent("PREFS\tGET\tgwcolors"));
    feed("GAME\treversi/1\tstandard\tReversi\t2\t2\t\nOK\nOK\nPREF bghome left\nOK\nOK\nTIME 5 2026-11-24T21:05:33Z left=unl\nOK\nOK\n");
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
    CHECK(sent("SIGNIN\tcy\tcaps=tsyim"));
    feed("INFO You must be 13 or older and agree\nINFO to the terms and privacy statement.\nINFO You can read them at:\nINFO https://games.example.org/terms.htm\nASK\tagree\tType yes to agree, or show\n");
    pn_frame();
    CHECK(strstr(auth_info(), lines) != 0);                 /* each INFO line stays a line of its own */
    /* a wrong answer is asked again, and a question that comes with no lines keeps the ones it had */
    np_nsent = 0;
    CHECK(press("Type yes to agree, or show"));
    pn_text("maybe", 5);
    CHECK(press("Continue"));
    CHECK(sent("ANSWER\tagree\tmaybe"));
    feed("ASK\tagree\tType yes to agree, or show\n");
    pn_frame();
    CHECK(strstr(auth_info(), lines) != 0);
    /* the terms are read through show, in a window that scrolls, and the question is still there after it */
    np_nsent = 0;
    CHECK(press("Read the terms"));
    CHECK(sent("ANSWER\tagree\tshow"));
    feed("TEXT Terms of use\nTEXT\nTEXT This server keeps sign-up emails.\nINFO You must be 13 or older and agree\nINFO to the terms and privacy statement.\nASK\tagree\tType yes to agree, or show\n");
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
static const char *BODY_ROLL = "P 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nCA 1 0\n";
static const char *BODY_MOVE = "P 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ move\nD 5 2\nDR 5 2\nM 13-8\nM 13-11\n";
static const char *BODY_DONE = "P 1 -2 0 0 0 1 5 0 3 0 0 0 0 -4 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ move\nDR 5 2\n";
static void backgammon_pointer(void);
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
    CHECK(sent("LIST\ttable=7"));
    feed("TABLE 7 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");
    CHECK(sent("CHATMODE"));
    feed("CHATMODE MODE open\nOK 0\n");              /* what players may say, asked for at every table */
    CHECK(sent("EVENTS\t7\t0\tkinds=*\tflags=MC") && !sent("WATCH\t7"));
    /* the table's own number is the last event it has: 5, with the board as of that event */
    feed("EVENT 7 1 JOIN 0 ann\nEVENT 7 2 JOIN 1 bot\nEVENT 7 3 START\nEVENT 7 4 NEXT 0\n");
    feed_board(7, 5, BODY_ROLL, "OK 5\n");
    CHECK(pn_proto_waiting() == 0);
    pn_frame();
    np_nsent = 0;
    pn_key(PN_K_ENTER, 0, 0);
    CHECK(sent("MOVE\t7\t@5/*/MC\troll"));
    feed("EVENT 7 6 ROLL 0 5 2\n");
    feed_board(7, 7, BODY_MOVE, "OK 7\n");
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
    CHECK(sent("MOVE\t7\t@7/*/MC\t13-8"));
    feed("EVENT 7 8 STEP 0 13 8\n");
    feed_board(7, 9, BODY_DONE, "OK done 9\n");
    np_now += 2000;                        /* the step's checker lands, and the board that waited for it is taken */
    pn_frame();
    pn_frame();
    np_nsent = 0;
    pn_key(PN_K_ENTER, 0, 0);
    CHECK(sent("END\t7\t@9/*/MC"));
    feed("EVENT 7 10 NEXT 1\n");
    feed_board(7, 11, "W 1\nQ roll\n", "OK 11\n");
    CHECK(gl_errors == 0);
    backgammon_pointer();
}

/* Picking a checker up and dropping it with the pointer, on a board of this player's (seat 0, home board at the bottom
 * right). The pointer is put where the board's point is drawn. */
static void bg_pointer_at(int kind, int touch, int point) {
    int c = point <= 12 ? 12 - point : point - 13;
    float bx = c < 6 ? 1.0f + (float)c : 8.1f + (float)(c - 6), by = point >= 13 ? 2.0f : 9.6f, px, py;
    if (tb_bg_left()) bx = 16.0f - bx;
    gx_project(bx, by, 0, &px, &py);
    pn_pointer(kind, px, py, 0, touch, 0);
}
static void bg_click(int point) { bg_pointer_at(PN_DOWN, 0, point); bg_pointer_at(PN_UP, 0, point); }
/* the bar is point 0 here */
static void bg_bar_at(int kind) {
    float px, py, bx = tb_bg_left() ? 16.0f - 7.05f : 7.05f;
    gx_project(bx, 5.8f, 0, &px, &py);
    pn_pointer(kind, px, py, 0, 0, 0);
}
static int count_moves(void) { int i, n = 0; for (i = 0; i < np_nsent; i++) if (!strncmp(np_sent[i], "MOVE\t7\t", 7)) n++; return n; }
static int bgs = 11;                    /* the number of the table's newest event */
/* the opponent has moved, and it is this player's turn with a 6 and a 1 */
static void bg_roll(const char *body) {
    char ev[64];
    while (pn_proto_waiting()) feed("OK\n");
    np_now += 1000;
    pn_timer(T_POLL);
    s_fmt(ev, sizeof ev, "EVENT 7 %d NEXT 0\nEVENT 7 %d ROLL 0 6 1\n", bgs + 1, bgs + 2);
    feed(ev);
    bgs += 3;
    s_fmt(ev, sizeof ev, "OK %d\n", bgs);
    feed_board(7, bgs, body, ev);
    np_now += 3000;
    pn_frame();
    pn_frame();
}
/* the reply to a step: its event and the board after it, the reply that says more steps are left */
static void bg_step(const char *from_to, const char *body) {
    char ev[64];
    s_fmt(ev, sizeof ev, "EVENT 7 %d STEP 0 %s\n", bgs + 1, from_to);
    feed(ev);
    bgs += 2;
    s_fmt(ev, sizeof ev, "OK more %d\n", bgs);
    feed_board(7, bgs, body, ev);
    np_now += 3000;
    pn_frame();
    pn_frame();
}
static int sent_move(const char *tok) {
    char l[48];
    s_fmt(l, sizeof l, "MOVE\t7\t@%d/*/MC\t%s", bgs, tok);
    return sent(l);
}
static void backgammon_pointer_run(void) {
    static const char *HEAD = "P 1 -2 0 0 0 0 5 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\n";
    static const char *ROLL61 = "D 6 1\nC 1 -\nW 0\nQ move\nN 2\nDR 6 1\nM 13-7\nM 24-18\nM 24-23\nM 8-2\nM 8-7\nM 6-5\n";
    static const char *AFTER_13_7 = "P 1 -2 0 0 0 0 5 1 3 0 0 0 -5\nP 13 4 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nD 1\nC 1 -\nW 0\nQ move\nN 1\nDR 6 1\nM 24-23\nM 8-7\nM 6-5\nM 7-6\n";
    char body[800], start[800];
    s_fmt(start, sizeof start, "%s%s", HEAD, ROLL61);
    bg_roll(start);
    /* a click on a checker that can move picks it up and sends nothing, and a click on the same place puts it back */
    np_nsent = 0;
    bg_pointer_at(PN_MOVE, 0, 13);
    CHECK(np_cursor == PF_CUR_GRAB);                 /* a checker that can be picked up is the open hand */
    bg_pointer_at(PN_MOVE, 0, 20);
    CHECK(np_cursor == PF_CUR_DEFAULT);
    bg_click(13);
    CHECK(count_moves() == 0 && np_cursor == PF_CUR_GRABBING);     /* in hand, it is the closed hand */
    bg_pointer_at(PN_MOVE, 0, 20);
    CHECK(np_cursor == PF_CUR_GRABBING);
    bg_click(13);
    CHECK(np_cursor == PF_CUR_GRAB);                 /* put back */
    bg_click(7);
    CHECK(count_moves() == 0 && np_cursor == PF_CUR_DEFAULT);
    /* a click on a place that is not marked puts it back, and a click on a marked one then does nothing */
    bg_click(13);
    bg_click(20);
    bg_click(7);
    CHECK(count_moves() == 0);
    /* a move over both dice to a place that is blocked is not offered */
    bg_click(24);
    bg_click(17);
    bg_click(18);
    CHECK(count_moves() == 0);
    /* one click picks a checker up and the next click drops it on a marked place, which sends the step */
    bg_click(13);
    bg_click(7);
    CHECK(sent_move("13-7") && count_moves() == 1);
    bg_step("13 7", AFTER_13_7);
    np_nsent = 0;
    bg_click(8);
    bg_click(7);
    CHECK(sent_move("8-7") && count_moves() == 1);
    while (pn_proto_waiting()) feed("OK\n");
    /* a move over both dice sends its first step at once and its second once the board after the first is in */
    bg_roll(start);
    np_nsent = 0;
    bg_click(13);
    bg_click(6);
    CHECK(sent_move("13-7") && count_moves() == 1);
    bg_step("13 7", AFTER_13_7);
    CHECK(sent_move("7-6") && count_moves() == 2);
    while (pn_proto_waiting()) feed("OK\n");
    /* pressing on a checker, dragging it and letting go on a marked place drops it there, and letting go
     * anywhere else puts it back */
    bg_roll(start);
    np_nsent = 0;
    bg_pointer_at(PN_DOWN, 0, 8);
    bg_pointer_at(PN_MOVE, 0, 5);
    bg_pointer_at(PN_UP, 0, 4);
    CHECK(count_moves() == 0);
    bg_click(2);
    CHECK(count_moves() == 0);
    bg_pointer_at(PN_DOWN, 0, 8);
    bg_pointer_at(PN_MOVE, 0, 4);
    bg_pointer_at(PN_UP, 0, 2);
    CHECK(sent_move("8-2") && count_moves() == 1);
    while (pn_proto_waiting()) feed("OK\n");
    /* a finger does the same: a tap picks up and a tap drops */
    bg_roll(start);
    np_nsent = 0;
    bg_pointer_at(PN_DOWN, 1, 24);
    bg_pointer_at(PN_UP, 1, 24);
    CHECK(count_moves() == 0);
    bg_pointer_at(PN_DOWN, 1, 18);
    bg_pointer_at(PN_UP, 1, 18);
    CHECK(sent_move("24-18") && count_moves() == 1);
    while (pn_proto_waiting()) feed("OK\n");
    /* a checker on the bar is picked up from the bar and dropped on the point it enters */
    bg_roll("P 1 -2 0 0 0 0 4 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 0 0 0 0 0 2\nB 1 0\nO 0 0\nD 6 1\nC 1 -\nW 0\nQ move\nN 2\nDR 6 1\nM bar-19\nM bar-24\n");
    np_nsent = 0;
    bg_click(8);
    bg_click(2);
    CHECK(count_moves() == 0);                       /* only the bar can move first */
    bg_bar_at(PN_DOWN);
    bg_bar_at(PN_UP);
    CHECK(count_moves() == 0);
    bg_click(19);
    CHECK(sent_move("bar-19") && count_moves() == 1);
    while (pn_proto_waiting()) feed("OK\n");
    /* with a double, a move over three of its dice goes one step after another */
    s_fmt(body, sizeof body, "%sD 3 3 3 3\nC 1 -\nW 0\nQ move\nN 4\nDR 3 3\nM 13-10\nM 24-21\nM 8-5\nM 6-3\n", HEAD);
    bg_roll(body);
    np_nsent = 0;
    bg_click(13);
    bg_click(4);
    CHECK(sent_move("13-10") && count_moves() == 1);
    bg_step("13 10", "P 1 -2 0 0 0 0 5 0 3 0 1 0 -5\nP 13 4 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nD 3 3 3\nC 1 -\nW 0\nQ move\nN 3\nDR 3 3\nM 10-7\nM 24-21\nM 8-5\nM 6-3\n");
    CHECK(sent_move("10-7") && count_moves() == 2);
    bg_step("10 7", "P 1 -2 0 0 0 0 5 1 3 0 0 0 -5\nP 13 4 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nD 3 3\nC 1 -\nW 0\nQ move\nN 2\nDR 3 3\nM 7-4\nM 24-21\nM 8-5\nM 6-3\n");
    CHECK(sent_move("7-4") && count_moves() == 3);
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}
/* Where the checkers are drawn: each checker's middle falls in the column of the point it is on (or on the bar), which is
 * what a click is read from, and the places do not depend on the graphics detail. */
static int spot_of(const char *spots, const char *name, int *x, int *y) {
    char line[80];
    const char *p = spots;
    size_t n = strlen(name);
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len < sizeof line) {
            memcpy(line, p, len);
            line[len] = 0;
            if (!strncmp(line, name, n) && line[n] == ' ' && sscanf(line + n, " %d %d", x, y) == 2) return 1;
        }
        if (!e) break;
        p = e + 1;
    }
    return 0;
}
/* the textures the whole screen holds, a Backgammon table with its lines and buttons, at each detail with and without large textures */
static void app_textures(int saved) {
    static const int DET[4] = {GX_LOW, GX_LOW, GX_HIGH, GX_HIGH};
    long held[4];
    int k, f;
    for (k = 0; k < 4; k++) {
        gx_set_large(0);
        gx_set_detail(DET[k] == GX_LOW ? GX_HIGH : GX_LOW);     /* a change forgets every texture */
        pn_frame();
        gx_set_detail(DET[k]);
        gx_set_large(k & 1);
        for (f = 0; f < 3; f++) pn_frame();
        held[k] = gx_stats_last()->tex_bytes;
    }
    printf("a Backgammon table in the app, textures held: low %ld, low large %ld, high %ld, high large %ld\n", held[0], held[1], held[2], held[3]);
    CHECK(held[1] > held[0] && held[3] > held[2]);
    CHECK(held[1] <= 2L * 1024 * 1024 - 640L * 480 * 2);        /* the whole screen at Low with large textures fits the 2 MB card */
    gx_set_large(0);
    gx_set_detail(saved);
    pn_frame();
}
static void backgammon_pieces(void) {
    static char first[4000], spots[4000];
    int detail, saved = A.detail;
    char name[40];
    bg_roll("P 1 -2 0 0 0 0 7 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 1\nB 1 1\nO 2 3\nD 6 1\nC 1 -\nW 0\nQ move\nN 2\nDR 6 1\nM bar-19\nM 13-7\n");
    for (detail = GX_LOW; detail <= GX_HIGH; detail++) {
        const char *p;
        int px = 0, py = 0, qx = 0, qy = 0, bx = 0, by = 0, cy, pitch, seen = 0;
        gx_set_detail(detail);
        pn_frame();
        pn_frame();
        pn_spots(spots, sizeof spots);
        if (detail == GX_LOW) memcpy(first, spots, sizeof first);
        CHECK(!strcmp(first, spots));                  /* the same places at every detail */
        CHECK(spot_of(spots, "point 1", &px, &py) && spot_of(spots, "point 2", &qx, &qy) && spot_of(spots, "bar", &bx, &by));
        cy = by;
        pitch = abs(px - qx);
        for (p = spots; (p = strstr(p, "checker ")) != 0; p++) {
            char key[8], c[2];
            int i, x, y, pt;
            if (sscanf(p, "checker %7s %d %1s %d %d", key, &i, c, &x, &y) != 5) continue;
            seen++;
            if (key[0] == 'b') {
                CHECK(abs(x - bx) < pitch / 2);
                continue;
            }
            pt = atoi(key + 1);
            s_fmt(name, sizeof name, "point %d", pt);
            CHECK(spot_of(spots, name, &qx, &qy));
            CHECK(abs(x - qx) < pitch / 3 + 1);            /* in the column, near its middle */
            CHECK(pt >= 13 ? y < cy : y > cy);                    /* on the half of the board it belongs to */
        }
        CHECK(seen >= 20 && gl_errors == 0);
    }
    app_textures(saved);
    gx_set_detail(saved);
    pn_frame();
}
/* The mark of a point that a picked checker may go to can be seen, however many checkers the column holds. The marks are
 * painted before the checkers, so a mark inside a checker's outline is hidden. A column of five or more closes up as it
 * grows, so the place after its last checker is the place of that checker. This puts 1 to 15 checkers on a point of the
 * bottom half and of the top half, picks up a checker that can move there, and checks that the mark is not inside the
 * outline of any checker of the column. */
static int mark_seen(const char *spots, const char *key, int *mx, int *my, int *rad) {
    char name[16];
    const char *p;
    s_fmt(name, sizeof name, "mark %s ", key + 1);
    p = strstr(spots, name);
    return p && sscanf(p + strlen(name), "%d %d %d", mx, my, rad) == 3;
}
static void backgammon_marks(void) {
    static char spots[8000];
    int half, c;
    for (half = 0; half < 2; half++) {
        for (c = 1; c <= 15; c++) {
            char body[400], key[8];
            const char *p;
            int px = 0, py = 0, qx = 0, qy = 0, mx = 0, my = 0, rad = 0, cr, seen = 0;
            /* ann has one checker on point 8 and one on point 20, each a step from point 7 or 19, which holds c of hers */
            s_fmt(body, sizeof body, "P 1 -2 0 0 0 0 0 %d 1 0 0 0 0\nP 13 0 0 0 0 0 0 %d 1 0 0 0 0 0\nB 0 0\nO 0 0\nD 6 1\nC 1 -\nW 0\nQ move\nN 2\nDR 6 1\n"
                  "M 8-7\nM 8-2\nM 20-19\nM 20-14\n", half ? 0 : c, half ? c : 0);
            bg_roll(body);
            bg_click(half ? 20 : 8);
            pn_frame();
            pn_spots(spots, sizeof spots);
            s_fmt(key, sizeof key, "p%d", half ? 19 : 7);
            CHECK(spot_of(spots, half ? "point 19" : "point 7", &px, &py) && spot_of(spots, half ? "point 20" : "point 8", &qx, &qy));
            cr = (int)(abs(px - qx) * 0.46f + 0.5f);          /* a checker's radius in points: it is 0.46 of a column wide */
            CHECK(mark_seen(spots, key, &mx, &my, &rad));
            for (p = spots; (p = strstr(p, "checker ")) != 0; p++) {
                char k[8], who[2];
                int i, x, y;
                if (sscanf(p, "checker %7s %d %1s %d %d", k, &i, who, &x, &y) != 5 || strcmp(k, key)) continue;
                seen++;
                /* the mark's ring lies inside the checker's outline when its far edge is within it, with a margin of a tenth */
                CHECK((int)sqrt((double)((x - mx) * (x - mx) + (y - my) * (y - my))) + rad > cr * 11 / 10);
            }
            CHECK(seen == (c < 10 ? c : 9));
            bg_click(half ? 20 : 8);                    /* puts the checker back */
        }
    }
}
/* The automatic roll and end of turn: five seconds after the turn starts, and again once nothing is left to play, on a
 * clock the test sets. A click, a key or a screen reader's press stops a countdown. */
static void bg_start_turn(const char *body) {
    char ev[64];
    while (pn_proto_waiting()) feed("OK\n");
    /* the other player's turn first, so that this one is a new turn */
    np_now += 1000;
    pn_timer(T_POLL);
    s_fmt(ev, sizeof ev, "EVENT 7 %d NEXT 1\n", bgs + 1);
    feed(ev);
    bgs += 2;
    s_fmt(ev, sizeof ev, "OK %d\n", bgs);
    feed_board(7, bgs, "W 1\nQ roll\n", ev);
    np_now += 1000;
    pn_frame();
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    np_now += 1000;
    pn_timer(T_POLL);
    s_fmt(ev, sizeof ev, "EVENT 7 %d NEXT 0\n", bgs + 1);
    feed(ev);
    bgs += 2;
    s_fmt(ev, sizeof ev, "OK %d\n", bgs);
    feed_board(7, bgs, body, ev);
    np_now += 3000;
    pn_frame();
    pn_frame();
}
static void tick(int ms) {
    np_now += ms;
    pn_timer(T_GAME);
    pn_frame();
}
static void backgammon_auto(void) {
    static const char *HEAD = "P 1 -2 0 0 0 0 5 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\n";
    char roll[400], rollnocube[400], end[400];
    s_fmt(roll, sizeof roll, "%sC 1 -\nW 0\nQ roll\nCA 1 0\n", HEAD);
    s_fmt(rollnocube, sizeof rollnocube, "%sC 1 -\nW 0\nQ roll\nCA 0 0\n", HEAD);
    s_fmt(end, sizeof end, "%sD\nC 1 -\nW 0\nQ move\nN 0\nDR 6 1\n", HEAD);
    A.auto_turn = 1;
    /* the dice are rolled after five seconds, and the number counts down once a second */
    bg_start_turn(roll);
    CHECK(strstr(np_mirror, "Rolling in 5 seconds. Tap or press a key to double or wait.") != 0);
    np_nsent = 0;
    tick(1000);
    CHECK(strstr(np_mirror, "Rolling in 4 seconds") != 0);
    tick(2000);
    CHECK(strstr(np_mirror, "Rolling in 2 seconds") != 0 && count_moves() == 0);
    tick(2000);
    CHECK(sent_move("roll") && count_moves() == 1);
    CHECK(strstr(np_mirror, "Rolling in") == 0);
    while (pn_proto_waiting()) feed("OK\n");
    /* without a cube to offer the words say only to wait */
    bg_start_turn(rollnocube);
    CHECK(strstr(np_mirror, "Rolling in 5 seconds. Tap or press a key to wait.") != 0);
    /* a click stops it, anywhere, and the roll waits for the player */
    bg_start_turn(roll);
    np_nsent = 0;
    bg_click(20);
    pn_frame();
    CHECK(strstr(np_mirror, "Rolling in") == 0);
    tick(6000);
    CHECK(count_moves() == 0);
    CHECK(press("Roll"));
    CHECK(sent_move("roll") && count_moves() == 1);
    while (pn_proto_waiting()) feed("OK\n");
    /* a key stops it as well */
    bg_start_turn(roll);
    np_nsent = 0;
    tick(2000);
    pn_key('x', 0, 0);
    tick(6000);
    CHECK(count_moves() == 0 && strstr(np_mirror, "Rolling in") == 0);
    /* the double is there during the countdown and after it, and offering it stops the countdown */
    bg_start_turn(roll);
    np_nsent = 0;
    tick(2000);
    CHECK(press("Double to 2"));
    CHECK(sent_move("double") && count_moves() == 1);
    tick(6000);
    CHECK(count_moves() == 1);
    while (pn_proto_waiting()) feed("OK\n");
    /* with the setting off nothing counts */
    A.auto_turn = 0;
    bg_start_turn(roll);
    CHECK(strstr(np_mirror, "Rolling in") == 0);
    np_nsent = 0;
    tick(9000);
    CHECK(count_moves() == 0);
    A.auto_turn = 1;
    /* once nothing is left to play the turn is ended after five seconds */
    bg_start_turn(end);
    CHECK(strstr(np_mirror, "Ending your turn in 5 seconds. Tap or press a key to undo.") != 0);
    np_nsent = 0;
    tick(4000);
    CHECK(strstr(np_mirror, "Ending your turn in 1 second.") != 0 && !sent("END\t7\t@0"));
    tick(1000);
    {
        char l[40];
        s_fmt(l, sizeof l, "END\t7\t@%d/*/MC", bgs);
        CHECK(sent(l));
    }
    while (pn_proto_waiting()) feed("OK\n");
    /* a key stops that one, and Done and Undo stay with the player */
    bg_start_turn(end);
    np_nsent = 0;
    pn_key('x', 0, 0);
    tick(7000);
    CHECK(!sent("END") && strstr(np_mirror, "Ending your turn") == 0);
    CHECK(press("Done"));
    CHECK(strstr(np_nsent ? np_sent[0] : "", "END") != 0);
    while (pn_proto_waiting()) feed("OK\n");
    /* a die that cannot be played leaves the turn complete when the board is read afresh, and Done sends it */
    s_fmt(end, sizeof end, "%sD 1\nC 1 -\nW 0\nQ move\nN 0\nDR 6 1\n", HEAD);
    bg_start_turn(end);
    np_nsent = 0;
    pn_key('x', 0, 0);
    CHECK(press("Done"));
    CHECK(strstr(np_nsent ? np_sent[0] : "", "END") != 0);
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}

static void backgammon_pointer(void) {
    /* with the home board at the bottom left, as the earlier tests left it, and at the bottom right */
    backgammon_pointer_run();
    A.bg_left = 0;
    backgammon_pointer_run();
    backgammon_pieces();
    backgammon_marks();
    A.bg_left = 1;
    backgammon_pieces();
    backgammon_marks();
    backgammon_auto();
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
    CHECK(sent("COMMAND\t7\t/report he was rude") && !sent("CHAT\t7\t/report he was rude"));
    feed("INFO Your report was sent.\nOK\n");
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    /* a plain line is said, and a slash line is run */
    np_nsent = 0;
    pn_text("/resign", 7);
    pn_key(PN_K_ENTER, 0, 1);
    pn_frame();
    CHECK(sent("COMMAND\t7\t/resign"));
    feed("DIALOG resign 7\nINFO Resign this game? bot wins. Leaving the table never resigns.\nOK\n");
    pn_frame();
    CHECK(app_modal_open());
    np_nsent = 0;
    CHECK(press("Yes"));
    CHECK(sent("COMMAND\t7\tYES\t/resign"));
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
    feed("TABLE 9 backgammon/1 standard 1/2 open ann,- turn=86400 bot=0\nOK\n");
    feed("CHATMODE MODE open\nOK 0\n");
    CHECK(sent("EVENTS\t9\t0\tkinds=*\tflags=MC"));
    /* a waiting table has its static data and no board yet */
    feed("EVENT 9 1 RULES 1\nBRD 24\nEVENT 9 2 JOIN 0 ann\nOK 2\n");
    CHECK(!tb_started());
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t2\tkinds=*\tflags=MC") && count_sent("LIST\ttable=9") == 1);
    feed("EVENT 9 3 JOIN 1 bot\nEVENT 9 4 START\nEVENT 9 5 NEXT 1\n");
    feed_board(9, 6, "P 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 1\nQ roll\nS bot to move\n", "OK 6\n");
    CHECK(count_sent("LIST\ttable=9") == 2);     /* the events changed the table: it is read again */
    feed("TABLE 9 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");
    feed("TABLE 9 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");
    np_now += 2000;
    pn_frame();
    pn_frame();
    CHECK(tb_started());
    /* a table that is playing is not read again every second, as a waiting one is */
    np_nsent = 0;
    pn_timer(T_POLL);
    CHECK(count_sent("LIST\ttable=9") == 0 && sent("EVENTS\t9\t6\tkinds=*\tflags=MC"));
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}

/* A reply with a gap, or with a body that is cut short, lost a line: none of it is taken, and the next request
 * names the same number again. Events already taken are not taken twice. */
static void lost_lines(void) {
    while (pn_proto_waiting()) feed("OK\n");
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t6\tkinds=*\tflags=MC"));
    feed("EVENT 9 8 CHAT 1 hello\nOK 8\n");                       /* event 7 is missing */
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t6\tkinds=*\tflags=MC"));
    feed("EVENT 9 7 CHAT 1 hello\nEVENT 9 8 BOARD 3\nW 0\nOK 8\n");  /* a body of three lines, with one */
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t6\tkinds=*\tflags=MC"));
    /* a run of placeholders is one line, and events already seen are skipped */
    feed("EVENT 9 7..8 -\nEVENT 9 9 CHAT 1 hi\nOK 9\n");
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t9\tkinds=*\tflags=MC"));
    feed("EVENT 9 9 CHAT 1 hi\nOK 9\n");                          /* an old reply that came late */
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t9\tkinds=*\tflags=MC"));
    feed("OK 9\n");
    /* an event that is a placeholder in the middle of the reply */
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    feed("EVENT 9 10 CHAT 0 one\nEVENT 9 11..12 -\nEVENT 9 13 CHAT 0 two\nOK 13\n");
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t13\tkinds=*\tflags=MC"));
    feed("OK 13\n");
    while (pn_proto_waiting()) feed("OK\n");
    np_now += 5000;
    pn_frame();
    CHECK(tb_events_waiting() == 0);
    /* the lines that were said are in the table talk, which counted them while it was closed */
    CHECK(press("Table talk, new messages"));
    pn_frame();
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(gl_errors == 0);
}

/* The other player's turn is played back one event after another, the dice first and then each step, and the view
 * that follows waits for the last of them, so the turn never jumps to its result. */
static void opponent_turn(void) {
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(bg_event_ms("STEP\t1\t24\t18", 0) == 480 && bg_event_ms("STEP\t0\t24\t18", 0) == 0);    /* the other player's step takes time, our own none */
    CHECK(bg_event_ms("STEP\t1\t24\t18", 6) < 480 && bg_event_ms("STEP\t1\t24\t18", 12) == 0);    /* a backlog is played faster, then not shown */
    CHECK(bg_event_ms("ROLL\t1\t3\t1", 0) > 1000 && bg_event_ms("ROLL\t1\t3\t1", 9) == 0);
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    CHECK(sent("EVENTS\t9\t13\tkinds=*\tflags=MC"));
    feed("EVENT 9 14 ROLL 1 3 1\nEVENT 9 15 STEP 1 1 4\nEVENT 9 16 STEP 1 1 2\nEVENT 9 17 NEXT 0\n");
    feed_board(9, 18, "P 1 -1 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nS Your move\nCA 1 0\n", "OK 18\n");
    CHECK(tb_events_waiting() == 4);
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
    /* the end of the game is announced after the last step is played and the board that follows it is in */
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    feed("EVENT 9 19 STEP 1 1 3\nEVENT 9 20 END win 1 1 single\n");
    feed_board(9, 21, "P 1 0 0 -1 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW -\nQ over\nS Game over: bot wins\n", "OK 21\n");
    feed("TABLE 9 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");    /* the end changes the table */
    pn_frame();                                         /* the step */
    CHECK(tb_events_waiting() == 1 && !tb_over());
    np_now += 500;
    pn_frame();                                         /* the end is reached, with the board after it waiting */
    CHECK(tb_events_waiting() == 0);
    np_now += 2000;
    pn_frame();
    pn_frame();
    CHECK(tb_over());
    while (pn_proto_waiting()) feed("OK\n");
    /* Grid Words: the other player's tiles fly in one after another, and a word of seven tiles takes about two
     * seconds at most; our own play does not hold the table, and a backlog is not shown flying */
    {
        const game_def *g = game_for("gridwords/1");
        g->event("PLAY\t1\t8\t8\tH\tFEEDING\t12", 0);
        CHECK(g->event_ms("X\t8\t8\tF\t9\t8\tE\t10\t8\tE\t11\t8\tD\t12\t8\tI\t13\t8\tN\t14\t8\tG", 0) == 6 * 150 + 420);
        CHECK(g->event_ms("X\t8\t8\tF\t9\t8\tE\t10\t8\tE\t11\t8\tD\t12\t8\tI\t13\t8\tN\t14\t8\tG", 0) <= 2000);
        CHECK(g->event_ms("X\t8\t8\tF", 3) == 0);
        g->event("PLAY\t0\t8\t8\tH\tFEE\t12", 0);
        CHECK(g->event_ms("X\t8\t8\tF\t9\t8\tE\t10\t8\tE", 0) == 0);
    }
    CHECK(gl_errors == 0);
}

/* The table talk shows its newest line when it opens and when a line comes in, and leaves a log alone that the player scrolled up to
 * read, with a mark that says more has come in. */
static int chat_seq = 21;
static void chat_lines(int n) {
    char l[100];
    int i;
    while (pn_proto_waiting()) feed("OK\n");
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    for (i = 0; i < n; i++) {
        chat_seq++;
        s_fmt(l, sizeof l, "EVENT 9 %d CHAT 0 line number %d, said a little while ago\n", chat_seq, chat_seq);
        feed(l);
    }
    s_fmt(l, sizeof l, "OK %d\n", chat_seq);
    feed(l);
    while (pn_proto_waiting()) feed("OK\n");
    np_now += 5000;
    pn_frame();
    pn_frame();
}
static void chat_follows(void) {
    float y, max, h, was;
    int id = ui_id("chat", 3);
    np_w = 800; np_h = 700; np_scale = 1;
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    chat_lines(40);
    CHECK(press("Table talk, new messages") || press("Table talk"));
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(max > 200 && y == max);                                   /* it opens at the newest line */
    /* a line that comes in while it is open scrolls into view */
    chat_lines(3);
    settle_frames();
    was = max;
    ui_scroll_info(id, &y, &max, &h);
    CHECK(max > was && y == max);
    /* the player reads further up: new lines leave it where it is, and the mark says so */
    ui_wheel(400, 300, 0, -200);
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y > 0 && y < max - 100);
    was = y;
    chat_lines(2);
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y == was && strstr(np_mirror, "New messages, press to go to the latest") != 0);
    /* the mark takes it to the end */
    CHECK(press("New messages, press to go to the latest"));
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y == max && !strstr(np_mirror, "New messages, press"));
    /* the log is a fresh one each time the window opens, however far up it was left */
    ui_wheel(400, 300, 0, -300);
    settle_frames();
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    chat_lines(1);
    pn_frame();
    CHECK(press("Table talk, new messages") || press("Table talk"));
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y == max);
    /* what the player says comes into view too, from far up the log */
    ui_wheel(400, 300, 0, -300);
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y < max - 100);
    np_nsent = 0;
    CHECK(press("Say something"));
    pn_text("hello again", 11);
    pn_key(PN_K_ENTER, 0, 1);
    chat_lines(1);
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y == max);
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(gl_errors == 0);
}

/* What players may say: in preset mode the chat offers the server's phrases and no typing, and says one by its
 * number. With chat off there is no chat button. The mode is asked for again at every table. */
static void chat_modes(void) {
    while (pn_proto_waiting()) feed("OK\n");
    np_nsent = 0;
    app_ask_chat();
    CHECK(sent("CHATMODE"));
    feed("CHATMODE MODE preset\nCHATMODE 1 Hello!\nCHATMODE 2 Good luck!\nCHATMODE 3 Your turn.\nOK 3\n");
    CHECK(A.chat_mode == APP_CHAT_PRESET && A.nphr == 3 && !strcmp(A.phr[1], "Good luck!"));
    pn_frame();
    CHECK(press("Table talk"));
    pn_frame();
    CHECK(!press("Say something"));                                  /* no typing box, no keyboard */
    CHECK(press("Say a phrase"));
    pn_frame();
    np_nsent = 0;
    CHECK(press("2. Good luck!"));
    CHECK(sent("CHAT\t9\t2"));
    while (pn_proto_waiting()) feed("OK\n");
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    app_ask_chat();
    feed("CHATMODE MODE off\nOK 0\n");
    pn_frame();
    pn_frame();
    CHECK(A.chat_mode == APP_CHAT_OFF && !press("Table talk") && !press("Table talk, new messages"));
    app_ask_chat();
    feed("CHATMODE MODE open\nOK 0\n");
    pn_frame();
    CHECK(A.chat_mode == APP_CHAT_OPEN && A.nphr == 0 && press("Table talk"));
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}

/* Safety: the report window sends the reason as REPORTTEXT lines and then REPORT, whatever the chat mode, ignoring and the privacy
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
    CHECK(sent("REPORTTEXT\the was rude to me all game") && sent("REPORT\t9\tbob"));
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
    feed("CHATMODE MODE open\nOK 0\n");
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    pn_frame();
    if (!press("Say something")) { CHECK(press("Table talk")); pn_frame(); }
    CHECK(press("Say something"));
    pn_text("hello", 5);
    np_nsent = 0;
    pn_key(PN_K_ENTER, 0, 1);
    pn_frame();
    CHECK(sent("CHAT\t9\thello"));
    feed("ERROR MUTED Your chat is turned off.\n");
    pn_frame();
    CHECK(strstr(tb_chat_note(), "chat is turned off") != 0);
    /* a long answer to a command is read in a window that scrolls */
    CHECK(press("Say something"));
    pn_text("/phrases", 8);
    pn_key(PN_K_ENTER, 0, 1);
    pn_frame();
    feed("OK\n");                                         /* what polling asked for first */
    feed("INFO 1 Hello!  2 Good luck!  3 Have fun!\nINFO 4 Thanks for the game!  5 Your turn.\nINFO 6 Take your time.\nOK\n");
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
    CHECK(sent("IGNORE\tADD\tbob"));
    feed("OK\n");
    CHECK(sent("IGNORE\tLIST"));
    feed("IGNORE bob\nOK 1\n");
    CHECK(app_ignored("bob") && !app_ignored("cy"));
    np_nsent = 0;
    settings_open();
    CHECK(sent("PROFILE") && sent("IGNORE\tLIST"));
    feed("PROFILE invites.known off\nPROFILE stats.hidden off\nOK\n");
    feed("IGNORE bob\nOK 1\n");
    pn_frame();
    pn_frame();
    np_nsent = 0;
    CHECK(!press("Email me when someone invites me to a table"));     /* this server does not mail invitations: no such option */
    CHECK(press("Hide my statistics from other players"));
    CHECK(sent("PROFILE\tSET\tstats.hidden\ton"));
    CHECK(press("Stop ignoring"));
    CHECK(sent("IGNORE\tDELETE\tbob"));
    while (pn_proto_waiting()) feed("OK\n");
    /* the automatic roll and end of turn are on, and Settings turns them off and on */
    CHECK(A.auto_turn && press("Automatic roll and end of turn"));
    CHECK(press("Save"));
    pn_frame();
    CHECK(!A.auto_turn);
    settings_open();
    while (pn_proto_waiting()) feed("OK\n");
    pn_frame();
    pn_frame();
    CHECK(press("Automatic roll and end of turn") && press("Save"));
    pn_frame();
    CHECK(A.auto_turn);
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(gl_errors == 0);
}

/* A table's number that is after the server's newest event (the server started over): the table opens again from the start. */
static void server_started_over(void) {
    char l[64];
    while (pn_proto_waiting()) feed("OK\n");
    np_nsent = 0;
    np_now += 1000;
    pn_timer(T_POLL);
    s_fmt(l, sizeof l, "EVENTS\t9\t%d\tkinds=*\tflags=MC", chat_seq);
    CHECK(sent(l));
    feed("ERROR RANGE 21 is after the last event\n");
    CHECK(sent("LIST\ttable=9") && sent("CHATMODE"));
    feed("TABLE 9 backgammon/1 standard 2/2 playing ann,bot turn=86400 bot=1\nOK\n");
    CHECK(sent("EVENTS\t9\t0\tkinds=*\tflags=MC"));
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}

/* Graphics detail has two steps, and Large textures is a switch of its own. Both are stored with the other settings. */
static void settings_choices(void) {
    char v[16];
    while (pn_proto_waiting()) feed("OK\n");
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    settings_open();
    pn_frame();
    pn_frame();
    CHECK(!press("Extreme"));
    CHECK(press("Large textures") && press("Save"));
    pn_frame();
    CHECK(A.large && gx_large() == 1 && A.detail == GX_HIGH);
    CHECK(pf_store_get("large", v, sizeof v) >= 0 && !strcmp(v, "on"));
    /* the switch does not depend on the step */
    settings_open();
    pn_frame();
    CHECK(press("Low") && press("Save"));
    pn_frame();
    CHECK(A.detail == GX_LOW && gx_detail() == GX_LOW && A.large && gx_large() == 1);
    CHECK(pf_store_get("detail", v, sizeof v) >= 0 && !strcmp(v, "low"));
    settings_open();
    pn_frame();
    CHECK(press("Large textures") && press("Save"));
    pn_frame();
    CHECK(!A.large && gx_large() == 0 && A.detail == GX_LOW);
    CHECK(pf_store_get("large", v, sizeof v) >= 0 && !strcmp(v, "off"));
    settings_open();
    pn_frame();
    CHECK(press("High") && press("Save"));
    pn_frame();
    CHECK(A.detail == GX_HIGH && pf_store_get("detail", v, sizeof v) >= 0 && !strcmp(v, "high"));
    CHECK(gl_errors == 0);
}

/* The settings a device starts with: the player's own choice first, then what the platform suggests, then the core's. The old Extreme step loads as High. */
static void settings_load(void) {
    char v_stay[8];
    int saved_feats = np_feats;
    np_feats = 0;
    /* nothing stored, nothing suggested */
    pf_store_set("detail", 0); pf_store_set("large", 0); pf_store_set("stay", 0);
    np_detail[0] = np_large[0] = np_stay[0] = 0;
    pn_start();
    CHECK(A.detail == GX_HIGH && gx_detail() == GX_HIGH && A.large == 0 && gx_large() == 0);
    signin_show("", 0);
    CHECK(signin_stay_is() == 0);
    /* Extreme, which an earlier version stored, is High, whatever the platform suggests */
    pf_store_set("detail", "extreme");
    pn_start();
    CHECK(A.detail == GX_HIGH && gx_detail() == GX_HIGH);
    strcpy(np_detail, "low");
    pn_start();
    CHECK(A.detail == GX_HIGH);
    /* Low and High are kept as they were stored */
    pf_store_set("detail", "low");
    pn_start();
    CHECK(A.detail == GX_LOW && gx_detail() == GX_LOW);
    pf_store_set("detail", "high");
    pn_start();
    CHECK(A.detail == GX_HIGH);
    /* nothing stored: the platform's suggestion, and Extreme from a platform is not a step any more */
    pf_store_set("detail", 0);
    pn_start();
    CHECK(A.detail == GX_LOW);
    strcpy(np_detail, "extreme");
    pn_start();
    CHECK(A.detail == GX_HIGH);
    np_detail[0] = 0;
    /* Large textures: stored on and off, and the platform's suggestion only until the player has chosen */
    pf_store_set("large", "on");
    pn_start();
    CHECK(A.large == 1 && gx_large() == 1);
    pf_store_set("large", "off");
    strcpy(np_large, "on");
    pn_start();
    CHECK(A.large == 0 && gx_large() == 0);
    pf_store_set("large", 0);
    pn_start();
    CHECK(A.large == 1 && gx_large() == 1);
    np_large[0] = 0;
    pn_start();
    CHECK(A.large == 0);
    /* Stay signed in is unchecked where the platform says nothing, checked where it says on, and the player's choice wins either way */
    signin_show("", 0);
    CHECK(signin_stay_is() == 0);
    strcpy(np_stay, "on");
    pf_store_set("stay", 0);
    signin_show("", 0);
    CHECK(signin_stay_is() == 1);
    signin_stay(0);                                   /* the player clears it */
    CHECK(pf_store_get("stay", v_stay, sizeof v_stay) >= 0 && !strcmp(v_stay, "off"));
    pn_start();
    signin_show("", 0);
    CHECK(signin_stay_is() == 0);
    signin_stay(1);
    signin_show("", 0);
    CHECK(signin_stay_is() == 1);
    np_stay[0] = 0;
    signin_show("", 0);
    CHECK(signin_stay_is() == 1);                     /* checked once, and kept where the platform says nothing */
    signin_stay(0);
    signin_show("", 0);
    CHECK(signin_stay_is() == 0);
    /* the choice an old version stored, "on", is still on */
    pf_store_set("stay", "on");
    signin_show("", 0);
    CHECK(signin_stay_is() == 1);
    pf_store_set("stay", 0); pf_store_set("large", 0); pf_store_set("detail", 0);
    np_feats = saved_feats;
    pn_start();
    CHECK(gl_errors == 0);
}

/* A table of a game Play has no board for: it says so, and reads none of its events */
static void coming_soon(void) {
    CHECK(pn_proto_waiting() == 0);
    np_nsent = 0;
    app_go("#/table/3");
    feed("TABLE 3 checkers/1 american 1/2 open bot,- turn=86400 bot=0\nOK\n");
    CHECK(sent("WATCH\t3"));
    CHECK(!sent("EVENTS\t3\t0\tkinds=*\tflags=MC"));
    pn_frame();
    CHECK(gl_errors == 0);
}

/* ---- what a frame costs, at each graphics detail ----------------------------------------------------------------------
 * Each game's board, from a real view of its first or a later move, drawn at each detail, against the budgets in
 * docs/platform.md. */
static const char *VIEWS[5][2] = {
    {"backgammon/1", "BRD 24\nP 1 -2 0 0 0 0 5 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nD 6 2\nC 1 -\nW 0\nQ move\nN 2\nDR 6 2\nM 13-11\nM 13-7\nM 24-18\nM 8-6\n"},
    {"reversi/1", "BRD 8 8\nR 1 01010101\nR 2 10101010\nR 3 01010101\nR 4 10101010\nR 5 01010101\nR 6 10101010\nR 7 01010101\nR 8 1010101.\nC 32 31\nW 0\nS Your move\nM h8\n"},
    {"gridwords/1", "BRD 15 15\nCTR 8 8\nPRM TW 1 1 8 1 15 1 1 8 15 8 1 15 8 15 15 15\nPRM DW 2 2 14 2 3 3 13 3 4 4 12 4 8 8 4 12 12 12 3 13\nPRM TL 6 2 10 2 8 4 5 5 11 5 2 6 14 6 4 8 12 8 2 10\nPRM DL 4 1 12 1 7 3 9 3 1 4 15 4 6 6 10 6 3 7 7 7\nTIL A 1 9\nTIL E 1 11\nTIL M 3 2\nTIL V 5 2\nTIL D 2 4\nR AEVMAMD\nK 0 7\nK 1 7\nBAG 86\nT 0 0\nT 1 0\nW 0\nS Your move\n"},
    {"cannonfire/1", "ARN 72 63\nZ 0 UVSTRNMNLNNNPRUTWWWX\\[]______`_a_^_]\\ZYZZYZYZXZYYYYXWVVVUUUS\nZ 60 SRQPOPQQTTVV\nK 0 17 100\nK 1 49 100\nA 0 45 50\nA 1 135 50\nL 0 4\nL 1 4\nN -3\nW 0\nB 72 0\nT 0 0\nT 1 0\nS Your shot\n"},
    {"rummytile/1", "TIL RBKY 13 2 2\nP 78\nC 14 14\nI 0 0\nG 0 0\nW 0\nH R1 R2 R7 R9 R12 B9 B10 B12 K2 K7 K8 Y1 Y3 Y6\nTP 0 0 none\nS Your turn: play tiles, or end the turn to draw a tile\n"}};

/* a game's board drawn n times at the detail the core has now; ups[i] is how many uploads of pixels frame i made, and the last frame's cost comes back */
static gx_stats scene_frames(int g, int w, int h, int n, int *ups) {
    static gx_item items[3000];
    static char text[4000];
    const char *lines[80];
    const game_def *d = game_for(VIEWS[g][0]);
    g_scene sc;
    int k = 0, i;
    char *p;
    gx_stats st;
    np_w = w; np_h = h;
    tabify(VIEWS[g][1], text);
    for (p = strtok(text, "\n"); p && k < 80; p = strtok(0, "\n")) lines[k++] = p;
    memset(&sc, 0, sizeof sc);
    sc.items = items; sc.max = 3000;
    d->open();
    d->view(k, lines);
    for (i = 0; i < n; i++) {
        int before = gl_up_total;
        sc.n = 0;
        d->frame(100.0 + i, &sc);
        gx_begin(0x14171b);
        gx_scene(0, 0, gx_w(), gx_h(), &sc.view, sc.items, sc.n, sc.bg);
        gx_end();
        if (ups) ups[i] = gl_up_total - before;
    }
    st = *gx_stats_last();
    d->close();
    return st;
}
/* a game's board drawn at the detail, with the card's textures made anew: what the frame cost. The uploads of the frames are in gf_ups, and every upload's size in gl_up. */
static int gf_ups[2];
/* the detail and Large textures, with every texture forgotten */
static int want_large;
static void fresh_detail(int detail) {
    gx_set_detail(detail == GX_LOW ? GX_HIGH : GX_LOW);     /* a change forgets every texture */
    gx_set_large(want_large);
    np_w = 64; np_h = 64; gx_begin(0); gx_end();
    gx_set_detail(detail);
}
static gx_stats game_frame_l(int g, int detail, int large, int w, int h) {
    gx_stats st;
    want_large = large;
    fresh_detail(detail);
    gl_up_clear();
    st = scene_frames(g, w, h, 2, gf_ups);        /* the second frame, with everything made */
    want_large = 0;
    return st;
}
static gx_stats game_frame(int g, int detail, int w, int h) { return game_frame_l(g, detail, 0, w, h); }
static double cpu_ms(const gx_stats *s) { return ((double)s->lit * 100 + (double)(s->verts - s->lit) * 30) / 233000.0; }

static void budgets(void) {
    int g;
    np_scale = 1;
    for (g = 0; g < 5; g++) {
        gx_stats lo = game_frame(g, GX_LOW, 640, 480), hi = game_frame(g, GX_HIGH, 1024, 768);
        gx_stats lol = game_frame_l(g, GX_LOW, 1, 640, 480), hil = game_frame_l(g, GX_HIGH, 1, 1024, 768);
        long tri_cap = g == 0 ? 20000 : 10000, vert_cap = g == 0 ? 60000 : 30000;
        printf("textures held: %s low %ld, low large %ld, high %ld, high large %ld bytes; sheets %d+%d, large %d+%d\n", VIEWS[g][0], lo.tex_bytes, lol.tex_bytes, hi.tex_bytes, hil.tex_bytes, lo.sheets_c, lo.sheets_t, lol.sheets_c, lol.sheets_t);
        if (g == 0) printf("budgets: %s low %ld tris %ld calls %ld bytes, high %ld tris %ld verts %ld calls %ld bytes %.1f ms\n", VIEWS[g][0], lo.tris, lo.calls, lo.tex_bytes, hi.tris, hi.verts, hi.calls, hi.tex_bytes, cpu_ms(&hi));
        /* low: no lighting at all, at most 6,000 triangles and 100 calls for the whole screen (the board takes 5,000 and 40 of them),
         * the textures within 1 MB, and under half of what High draws */
        CHECK(lo.lit == 0);
        CHECK(lo.tris > 0 && lo.tris <= 5000);
        CHECK(lo.tris * 2 <= hi.tris);
        CHECK(lo.calls <= 40);
        CHECK(lo.tex_bytes <= 1024 * 1024);
        CHECK(lo.tex_bytes <= hi.tex_bytes);
        /* high: lit, within the budgets of a 16 MB card on a 233 MHz CPU */
        if (!(hi.tris <= tri_cap && hi.verts <= vert_cap)) printf("high %s: %ld tris %ld verts\n", VIEWS[g][0], hi.tris, hi.verts);
        CHECK(hi.tris <= tri_cap && hi.verts <= vert_cap);
        CHECK(hi.calls <= 300);
        CHECK(hi.tex_bytes <= 6L * 1024 * 1024);
        CHECK(cpu_ms(&hi) <= 30.0);
        CHECK(hi.tris >= lo.tris);
        /* large textures change the pictures and not the meshes. At High everything counted is the same. At Low the board is cut into more pieces,
         * which are a few more rectangles and draw calls (at most 16 triangles and 6 calls), and the picture sheets that hold more are bound more often. */
        CHECK(hil.tris == hi.tris && hil.verts == hi.verts && hil.calls == hi.calls && hil.lit == hi.lit);
        CHECK(lol.lit == 0 && lol.tris >= lo.tris && lol.tris <= lo.tris + 16 && lol.verts <= lo.verts + 48 && lol.calls <= lo.calls + 6 && lol.calls <= 40);
        CHECK(lol.tex_bytes >= lo.tex_bytes && hil.tex_bytes > hi.tex_bytes);
        /* the textures of a board at Low with the switch on still fit what a 2 MB card has left after its 640 by 480 frame buffer at 16 bits */
        CHECK(lol.tex_bytes <= 2L * 1024 * 1024 - 640L * 480 * 2);
        CHECK(g == 4 || lol.tex_bytes > lo.tex_bytes);
    }
    CHECK(gl_errors == 0);
}

/* ---- the textures at each graphics detail -------------------------------------------------------------------------------
 * Low's pictures are twice as wide and as high as they were and none is larger than 256 by 256, they stay under what High holds,
 * they are made once, and every upload is a whole number of 4-byte units a row. */
static int up_count(int w, int h) {
    int i, n = 0;
    for (i = 0; i < gl_nup; i++) if (gl_up[i].bpp == 4 && gl_up[i].w == w && gl_up[i].h == h) n++;
    return n;
}
static long up_largest(int *w, int *h, int sub_only) {
    int i;
    long best = 0;
    *w = *h = 0;
    for (i = 0; i < gl_nup; i++) if (gl_up[i].bpp == 4 && (!sub_only || gl_up[i].sub) && (long)gl_up[i].w * gl_up[i].h > best) { best = (long)gl_up[i].w * gl_up[i].h; *w = gl_up[i].w; *h = gl_up[i].h; }
    return best;
}
static void texture_sizes(void) {
    int g, w, h;
    np_scale = 1;
    for (g = 0; g < 5; g++) {
        gx_stats lo = game_frame(g, GX_LOW, 640, 480);
        long lo_area = up_largest(&w, &h, 0);
        /* a picture is uploaded when it is first drawn, and the next frame uploads nothing. Every row is a whole number of 4-byte units,
         * so a card left at GL's default alignment reads it right. */
        CHECK(gl_up_total > 0 && gf_ups[1] == 0 && gl_misaligned == 0);
        if (g == 0) {
            /* Backgammon: a board of 500 by 363 in four pieces, the dice's and the cube's faces at 256 by 128, and marks at 128 by 128 */
            CHECK(up_count(252, 252) == 2 && up_count(252, 115) == 2);
            CHECK(up_count(256, 128) == 2 && up_count(128, 128) >= 3);
        }
        if (g == 1) CHECK(up_count(252, 252) == 4 && up_count(128, 128) >= 1);        /* Reversi: a board of 500 by 500 in four pieces */
        if (g == 2 || g == 3) CHECK(up_count(252, 252) >= 2);
        {
            gx_stats hi = game_frame(g, GX_HIGH, 1024, 768);
            long hi_area = up_largest(&w, &h, 0);
            gx_stats hil;
            CHECK(gf_ups[1] == 0 && gl_misaligned == 0);
            hil = game_frame_l(g, GX_HIGH, 1, 1024, 768);
            CHECK(gf_ups[1] == 0 && gl_misaligned == 0);
            /* no picture at Low is larger than 256 by 256 or than High's largest, and the textures held at Low are fewer bytes than High's */
            CHECK(lo_area <= 256L * 256 && lo_area <= hi_area);
            CHECK(lo.tex_w <= 256 && lo.tex_h <= 256);
            CHECK(lo.tex_bytes <= 1024 * 1024 && lo.tex_bytes <= hi.tex_bytes && hi.tex_bytes <= hil.tex_bytes);
            CHECK(g == 4 || lo.tex_bytes < hi.tex_bytes);
        }
    }
    CHECK(gl_errors == 0);
}

/* a table of 54 tiles with a face each, drawn at Low on a small and a large screen: the faces are about twice as wide and as high as they
 * were, they are made once and held within fewer bytes than at High */
static void paint_test_face(pn_image *im, void *ctx) {
    pn_paint bg = pn_solid(0xf4efe4, 1);
    pn_fill_rect(im, 0, 0, (float)im->w, (float)im->h, &bg);
    tx_paint(im, (const char *)ctx, im->w / 2.0f, im->h * 0.54f, im->w * 0.6f, 700, 0x15181c, 1);
}
static gx_stats tile_table(int detail, int w, int h) {
    static gx_item items[60];
    static char labels[60][4];
    gx_view v;
    gx_stats st;
    int i, f;
    fresh_detail(detail);
    np_w = w; np_h = h;
    gl_up_clear();
    for (f = 0; f < 3; f++) {
        int before = gl_up_total;
        memset(items, 0, sizeof items);
        for (i = 0; i < 54; i++) {
            labels[i][0] = (char)('A' + i % 26); labels[i][1] = (char)('0' + i / 26); labels[i][2] = 0;
            /* a tile 0.74 by 1, with a face painted by its own function, as Rummy Tile Classic's are */
            items[i].t = GX_TILE; items[i].x = 1 + (float)(i % 12) * 1.2f; items[i].y = 1 + (float)(i / 12) * 1.5f; items[i].w = 0.74f; items[i].h = 1.0f;
            items[i].a = 0xfafafa; items[i].key = labels[i]; items[i].paint = paint_test_face; items[i].ctx = labels[i];
        }
        memset(&v, 0, sizeof v);
        v.w = 16; v.h = 11.6f; v.tilt = 20; v.pad = 0.15f; v.z = 0.8f;
        gx_begin(0x14171b); gx_scene(0, 0, gx_w(), gx_h(), &v, items, 54, 0x121519); gx_end();
        CHECK(f == 0 || gl_up_total == before);
    }
    st = *gx_stats_last();
    CHECK(gl_misaligned == 0);
    return st;
}
static void tile_faces(void) {
    gx_stats lo = tile_table(GX_LOW, 640, 480), hi, big;
    long lo_small = lo.tex_bytes;
    int faces = up_count(40, 53);
    CHECK(faces >= 50 && up_count(32, 43) == 0);                /* 40 by 53, where they were 32 by 43: never smaller than the tile is drawn */
    CHECK(lo.tex_bytes <= 1024 * 1024);
    hi = tile_table(GX_HIGH, 640, 480);
    CHECK(lo.tex_bytes < hi.tex_bytes);
    lo = tile_table(GX_LOW, 1024, 768);
    faces = up_count(64, 86);
    CHECK(faces >= 50);                                         /* 64 by 86, which they were */
    CHECK(lo.tex_bytes <= 1024 * 1024);
    hi = tile_table(GX_HIGH, 1024, 768);
    CHECK(lo.tex_bytes < hi.tex_bytes);
    /* with large textures the faces are 50 by 67, where they were 40 by 53, and the table still fits the 2 MB card */
    want_large = 1;
    big = tile_table(GX_LOW, 640, 480);
    CHECK(up_count(50, 67) >= 50 && big.tex_bytes > lo_small && big.tex_bytes <= 2L * 1024 * 1024 - 640L * 480 * 2);
    printf("a table of 54 tiles at Low: %ld bytes, with large textures %ld\n", lo_small, big.tex_bytes);
    big = tile_table(GX_LOW, 1024, 768);
    CHECK(big.tex_bytes <= 2L * 1024 * 1024 - 640L * 480 * 2);
    want_large = 0;
    CHECK(gl_errors == 0);
}

/* a player who goes from table to table at Low: the sheets fill with the pictures of the tables left, and are made empty when they run out. A board
 * is drawn from the first frame (from a texture of its own when the sheets are full), and from the third frame nothing is uploaded. */
static void tables_in_turn(void) {
    static const int order[10] = {1, 0, 2, 3, 4, 1, 0, 1, 2, 0};
    int k, large, ups[4];
    np_scale = 1;
    for (large = 0; large < 2; large++) {
        long most = 0;
        want_large = large;
        fresh_detail(GX_LOW);
        for (k = 0; k < 10; k++) {
            gx_stats st = scene_frames(order[k], 640, 480, 4, ups);
            CHECK(st.calls > 0 && st.tris > 0);
            CHECK(ups[3] == 0 && ups[2] == 0);
            CHECK(st.tex_bytes <= 2 * 1024 * 1024);
            if (st.tex_bytes > most) most = st.tex_bytes;
        }
        printf("tables in turn at Low%s: the most textures held %ld bytes\n", large ? " with large textures" : "", most);
    }
    want_large = 0;
    CHECK(gl_misaligned == 0 && gl_errors == 0);
}

/* a change of the detail makes the textures anew, once */
static void detail_change(void) {
    int ups[3], k;
    np_scale = 1;
    gx_set_detail(GX_HIGH);
    scene_frames(1, 1024, 768, 2, ups);
    for (k = 0; k < 3; k++) {
        static const int steps[3] = {GX_LOW, GX_HIGH, GX_LOW};
        gx_set_detail(steps[k]);
        scene_frames(1, k == 1 ? 1024 : 640, k == 1 ? 768 : 480, 3, ups);
        CHECK(ups[0] > 0 && ups[1] == 0 && ups[2] == 0);
    }
    CHECK(gl_misaligned == 0 && gl_errors == 0);
}

/* the lowest detail redraws only what changed, where the platform keeps the picture */
static void dirty_rectangles(void) {
    static gx_item items[4];
    gx_view v;
    gx_stats full, same, moved, again;
    int i;
    memset(&full, 0, sizeof full); memset(&same, 0, sizeof same); memset(&moved, 0, sizeof moved); memset(&again, 0, sizeof again);
    memset(items, 0, sizeof items);
    memset(&v, 0, sizeof v);
    v.w = 10; v.h = 6; v.tilt = 30;
    items[0].t = GX_BOX; items[0].x = 5; items[0].y = 3; items[0].w = 10; items[0].h = 6; items[0].d = 0.3f; items[0].a = 0x2a6a3a;
    items[1].t = GX_DISC; items[1].x = 2; items[1].y = 3; items[1].r = 0.5f; items[1].h = 0.3f; items[1].a = 0xe0e0e0;
    items[2].t = GX_DISC; items[2].x = 7; items[2].y = 4; items[2].r = 0.5f; items[2].h = 0.3f; items[2].a = 0xd04030;
    np_keep = 1;
    gx_set_detail(GX_LOW);
    np_w = 640; np_h = 480;
    gx_invalidate();
    for (i = 0; i < 4; i++) {
        gx_begin(0x14171b);
        gx_text("Hello", 20, 20, 16, 400, 0xffffff, 1, GX_LEFT);
        gx_scene(0, 40, gx_w(), gx_h() - 40, &v, items, 3, 0x14171b);
        gx_end();
        if (i == 0) full = *gx_stats_last();
        if (i == 1) { same = *gx_stats_last(); items[2].x = 8; }
        if (i == 2) { moved = *gx_stats_last(); gx_invalidate(); }
        if (i == 3) again = *gx_stats_last();
    }
    CHECK(full.tris > 0);
    CHECK(same.calls == 0 && same.tris == 0);              /* nothing changed: nothing is drawn */
    CHECK(moved.tris > 0 && moved.tris < full.tris);       /* one piece moved: its place is drawn, not the screen */
    CHECK(again.tris > moved.tris && again.tris >= full.tris - 4 && again.tris <= full.tris + 4);     /* a window uncovered: all of it again (the piece has moved, so a face or two more or fewer is in view) */
    np_keep = 0;
    gx_begin(0x14171b); gx_scene(0, 40, gx_w(), gx_h() - 40, &v, items, 3, 0x14171b); gx_end();
    gx_begin(0x14171b); gx_scene(0, 40, gx_w(), gx_h() - 40, &v, items, 3, 0x14171b); gx_end();
    CHECK(gx_stats_last()->tris > 0);                      /* a platform that does not keep it gets whole frames */
    CHECK(gl_errors == 0);
}

/* a card with a small largest texture, and a card that runs out of memory: pictures come out smaller and text and boards still draw */
static void card_limits(void) {
    gx_stats st;
    int i;
    gl_max_texture = 256;
    gx_reread_limits();
    st = game_frame_l(1, GX_HIGH, 1, 1024, 768);
    CHECK(st.tris > 0 && st.tex_w <= 256 && st.tex_h <= 256);
    /* the lowest detail on a card of 256 and one of 128: the sheets and the board's pieces are made no larger, and a board and a table of discs are drawn */
    for (i = 0; i < 2; i++) {
        int g, e0 = gl_errors;
        gl_max_texture = i ? 128 : 256;
        gx_reread_limits();
        for (g = 0; g < 2; g++) {
            st = game_frame(g, GX_LOW, 640, 480);
            CHECK(st.tris > 0 && gf_ups[1] == 0 && gl_misaligned == 0);
        }
        CHECK(gl_errors == e0);
    }
    gl_max_texture = 1024; gl_oom_above = 70000; gl_oom_count = 0;
    gx_reread_limits();
    st = game_frame_l(1, GX_HIGH, 1, 1024, 768);
    CHECK(gl_oom_count > 0 && st.tris > 0 && st.calls > 0);
    CHECK(st.tex_w * st.tex_h <= 70000 || st.tex_w * st.tex_h <= 1024 * 1024);
    gl_oom_above = 0;
    gx_reread_limits();
    CHECK(gl_errors == 0);
}

/* the invitation mail option: listed by PROFILE only while the server mails, on until the player turns it off */
static void invitation_mail(void) {
    while (pn_proto_waiting()) feed("OK\n");
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    np_nsent = 0;
    settings_open();
    CHECK(sent("PROFILE"));
    feed("PROFILE invites.known off\nPROFILE stats.hidden off\nPROFILE mail.invites on\nOK\n");
    feed("IGNORE bob\nOK 1\n");
    pn_frame();
    pn_frame();
    np_nsent = 0;
    CHECK(press("Email me when someone invites me to a table"));
    CHECK(sent("PROFILE\tSET\tmail.invites\toff"));
    feed("OK\n");
    CHECK(sent("PROFILE"));
    feed("PROFILE invites.known off\nPROFILE stats.hidden off\nPROFILE mail.invites off\nOK\n");
    pn_frame();
    pn_frame();
    np_nsent = 0;
    CHECK(press("Email me when someone invites me to a table"));       /* it is off now, so this turns it on */
    CHECK(sent("PROFILE\tSET\tmail.invites\ton"));
    /* the server stops mailing: the next reading leaves the option out */
    feed("OK\n");
    feed("PROFILE invites.known off\nPROFILE stats.hidden off\nOK\n");
    pn_frame();
    pn_frame();
    CHECK(!press("Email me when someone invites me to a table"));
    while (pn_proto_waiting()) feed("OK\n");
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(gl_errors == 0);
}

/* the window about a slow computer */
static void slow_frames(void) {
    int i, shown;
    char v[8];
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    app_slow_forget();
    /* the lowest detail never says it */
    A.detail = GX_LOW;
    for (i = 0; i < 60; i++) { np_now += 200; pn_frame(); }
    CHECK(!app_modal_open());
    /* quick frames say nothing */
    A.detail = GX_HIGH;
    np_now += 1000;
    for (i = 0; i < 200; i++) { np_now += 16; pn_frame(); }
    CHECK(!app_modal_open());
    /* slow ones, a few seconds of them, do */
    for (i = 0; i < 20; i++) { np_now += 200; pn_frame(); }
    CHECK(!app_modal_open());                        /* four seconds is not enough */
    for (i = 0; i < 10; i++) { np_now += 200; pn_frame(); }
    CHECK(app_modal_open());
    pn_frame();
    pn_frame();
    CHECK(strstr(np_mirror, "Drawing slowly") != 0 || strstr(np_mirror, "Don't show this again") != 0);
    /* OK closes it, and it does not come again in this session */
    CHECK(press("OK"));
    pn_frame();
    CHECK(!app_modal_open());
    for (i = 0; i < 60; i++) { np_now += 200; pn_frame(); }
    CHECK(!app_modal_open());
    CHECK(pf_store_get("slowmsg", v, sizeof v) < 0 || strcmp(v, "off") != 0);     /* it was not asked to stop */
    /* a new session, and this time the player asks not to be told again */
    app_slow_forget();
    np_now += 1000;
    for (i = 0; i < 30; i++) { np_now += 200; pn_frame(); }
    CHECK(app_modal_open());
    pn_frame();
    pn_frame();
    CHECK(press("Don't show this again"));
    pn_frame();
    CHECK(press("OK"));
    pn_frame();
    CHECK(!app_modal_open());
    CHECK(pf_store_get("slowmsg", v, sizeof v) >= 0 && !strcmp(v, "off"));
    for (i = 0; i < 60; i++) { np_now += 200; pn_frame(); }
    CHECK(!app_modal_open());
    shown = 0;
    (void)shown;
    A.detail = GX_HIGH;
    CHECK(gl_errors == 0);
}

/* The message of the day: a fixed-pitch face in a framed area of a fixed size, never wrapped, that scrolls. */
static void motd_window(void) {
    float y, max, h, w0, w1;
    int i, id = ui_id("motd", 1);
    char line[100], more[40];
    while (pn_proto_waiting()) feed("OK\n");
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    /* a column is the same width on every line: the fixed-pitch face gives every character one advance, spaces included */
    w0 = gx_measure_n("0", 1, 13, TX_MONO | 400);
    CHECK(w0 > 0);
    CHECK(gx_measure_n("            x", 13, 13, TX_MONO | 400) == 13 * w0);
    CHECK(gx_measure_n("iiiiiiiiiiiii", 13, 13, TX_MONO | 400) == gx_measure_n("WWWWWWWWWWWWW", 13, 13, TX_MONO | 400));
    /* a line of 73 columns, with leading spaces, and 99 more, 100 in all */
    A.motd[0] = 0;
    memset(line, ' ', 10);
    for (i = 10; i < 73; i++) line[i] = (char)('a' + i % 26);
    line[73] = 0;
    s_cat(A.motd, line, sizeof A.motd);
    for (i = 2; i <= 100; i++) {
        s_fmt(more, sizeof more, "\n    line %d", i);
        s_cat(A.motd, more, sizeof A.motd);
    }
    np_w = 800; np_h = 700; np_scale = 1;
    app_motd();
    pn_frame();
    pn_frame();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y == 0 && max > 0 && h > 0);
    /* the 73 columns are not wrapped: 100 lines are 100 line heights, however wide the line */
    {
        float expect_total = 100 * (13 * 1.4f);
        CHECK(h + max >= expect_total - 1 && h + max <= expect_total + 1);
    }
    /* the keys, the wheel and a drag scroll it, and the last line comes into view */
    pn_key(PN_K_DOWN, 0, 0);
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y > 0 && y < 20);
    pn_key(PN_K_PGDN, 0, 0);
    settle_frames();
    ui_scroll_info(id, &w1, &max, &h);
    CHECK(w1 > y + h / 2);
    pn_key(PN_K_PGUP, 0, 0);
    settle_frames();
    ui_scroll_info(id, &w0, &max, &h);
    CHECK(w0 < w1);
    CHECK(ui_wheel(400, 300, 0, 50));
    settle_frames();
    ui_scroll_info(id, &w0, &max, &h);
    CHECK(w0 > 0);
    pn_key(PN_K_END, 0, 0);
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y == max && y + h >= 100 * (13 * 1.4f) - 1);              /* the last line is in view */
    pn_key(PN_K_HOME, 0, 0);
    settle_frames();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(y == 0);
    /* a screen reader reaches the area, with the message as its label, and then the OK button */
    CHECK(strstr(np_mirror, "Message of the day. ") != 0 && strstr(np_mirror, " t Message of the day") != 0);
    /* a narrow screen: the same 73 columns, the text smaller, nothing wrapped */
    np_w = 360; np_h = 640;
    pn_frame();
    pn_frame();
    ui_scroll_info(id, &y, &max, &h);
    CHECK(max > 0 && h + max >= 100 * 6 * 1.4f - 1 && h + max <= 100 * 13 * 1.4f);
    np_w = 800; np_h = 700;
    pn_key(PN_K_ESC, 0, 0);
    pn_frame();
    CHECK(!app_modal_open());
    app_motd();                                                    /* open again, as the test that follows finds it */
    pn_frame();
    CHECK(gl_errors == 0);
}

/* A platform that keeps no session keeps the sign-in key itself, and signs in with it after the greeting. A key the
 * server refuses is forgotten and the sign-in screen asks for the password. */
static void kept_key(void) {
    char v[48];
    np_feats = PF_LINKS;
    pf_store_set("key", "ann.Kd8sV0q2LmZx7yTq4wR1nA");
    np_nsent = 0;
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    feed("OK\nOK\n");                                  /* IDENTIFY and GET motd */
    CHECK(sent("SIGNIN\tann\tcaps=tsyim\tkey=Kd8sV0q2LmZx7yTq4wR1nA"));
    feed("ERROR NOKEY This computer was signed out. Sign in again\n");
    CHECK(A.screen == SC_SIGNIN && pf_store_get("key", v, sizeof v) <= 0);
    CHECK(gl_errors == 0);
}

/* A platform that has no addresses for the parlor's pages has the core ask SERVICES after the greeting. The terms page is the
 * line SERVICE TERMS, the classic pages are at the same place, or at the HTTP service's port on the platform's host. A
 * platform's own addresses come first, and its fallbacks are used only where the server says nothing. */
static void links_from_the_server(void) {
    np_feats = PF_LINKS;
    np_classic[0] = np_terms[0] = np_host[0] = np_classic_fb[0] = np_terms_fb[0] = 0;
    /* the terms line gives both addresses, and the classic one has no port when the web site has an address of its own */
    np_nsent = 0;
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    CHECK(sent("SERVICES") > sent("GET\tmotd"));
    CHECK(!A.classic[0] && !A.terms[0]);
    feed("OK\nOK\n");
    feed("SERVICE DOCS 0 http://docs.example.test/\nSERVICE TERMS 0 https://games.example.test/terms.htm\n"
         "SERVICE HTTP 6500 HTTP_and_HTML\nSERVICE PARLORNET/1 6501 ParlorNet\nOK\n");
    CHECK(!strcmp(A.terms, "https://games.example.test/terms.htm") && !strcmp(A.classic, "https://games.example.test/"));
    /* no terms page: the HTTP service's port, on the host the platform names */
    np_nsent = 0;
    strcpy(np_host, "play.example.test");
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    feed("OK\nOK\n");
    feed("SERVICE HTTP 6500 HTTP_and_HTML\nSERVICE PARLORNET/1 6501 ParlorNet\nOK\n");
    CHECK(!strcmp(A.classic, "http://play.example.test:6500/") && !A.terms[0]);
    /* nothing from the server: the fallbacks, and nothing where there are none */
    strcpy(np_classic_fb, "https://fallback.example.test/");
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    feed("OK\nOK\n");
    feed("SERVICE PARLORNET/1 6501 ParlorNet\nOK\n");
    CHECK(!strcmp(A.classic, "https://fallback.example.test/") && !A.terms[0]);
    strcpy(np_terms_fb, "https://fallback.example.test/terms.htm");
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    feed("OK\nOK\n");
    feed("ERROR UNKNOWN no such request\n");                        /* an older server */
    CHECK(!strcmp(A.classic, "https://fallback.example.test/") && !strcmp(A.terms, "https://fallback.example.test/terms.htm"));
    /* what the server says wins over the fallbacks, and an address that is not http or https is not taken */
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    feed("OK\nOK\n");
    feed("SERVICE TERMS 0 https://games.example.test/terms.htm\nOK\n");
    CHECK(!strcmp(A.classic, "https://games.example.test/") && !strcmp(A.terms, "https://games.example.test/terms.htm"));
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    feed("OK\nOK\n");
    feed("SERVICE TERMS 0 file:///terms.htm\nOK\n");
    CHECK(!strcmp(A.classic, "https://fallback.example.test/") && !strcmp(A.terms, "https://fallback.example.test/terms.htm"));
    /* the platform's own addresses (the web's page) come first: nothing is asked */
    strcpy(np_classic, "https://parlornet.org/");
    strcpy(np_terms, "https://parlornet.org/terms.htm");
    np_nsent = 0;
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    CHECK(!sent("SERVICES") && !strcmp(A.classic, "https://parlornet.org/") && !strcmp(A.terms, "https://parlornet.org/terms.htm"));
    /* a platform with no links asks nothing and has no addresses */
    np_feats = 0;
    np_nsent = 0;
    pn_start();
    feed("PARLORNET/1 test AUTH=password SIGNUP=password\n");
    CHECK(!sent("SERVICES") && !A.classic[0] && !A.terms[0]);
    np_classic[0] = np_terms[0] = np_host[0] = np_classic_fb[0] = np_terms_fb[0] = 0;
    CHECK(gl_errors == 0);
}

/* The sign-in screen under the message of the day: the window has the keyboard, and the name field behind it does not, so no focus ring is drawn
 * over the window. */
static void field_behind_a_window(void) {
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    A.me[0] = 0;
    signin_show("", 0);
    pn_frame();
    CHECK(ui_focused() == ui_id("signin", 3));          /* with nothing over it the name field has the keyboard */
    A.motd[0] = 0;
    s_cat(A.motd, "Welcome.", sizeof A.motd);
    app_motd();
    pn_frame();
    pn_frame();
    CHECK(ui_focused() != ui_id("signin", 3) && ui_focused() == ui_id("motd", 2));
    pn_key('x', 0, 0);                                    /* a key typed with the window up does not reach the field behind it */
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    CHECK(gl_errors == 0);
}

/* The platform's readout is drawn in the corner of every frame, and goes away when it is taken away */
static void readout_in_the_corner(void) {
    gx_stats a, b, c;
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    pn_readout("");
    pn_frame();
    a = *gx_stats_last();
    pn_readout("12.5 frames/s, 80 ms/frame\ndraw calls 35");
    pn_frame();
    b = *gx_stats_last();
    CHECK(b.tris > a.tris && b.calls >= a.calls);            /* the panel and its text */
    pn_readout("");
    pn_frame();
    c = *gx_stats_last();
    CHECK(c.tris == a.tris);
    CHECK(gl_errors == 0);
}

/* Full screen that a table asked for ends when the table closes. Full screen that the platform went to by itself, as a program
 * that fills the screen all the time does, stays. */
static void full_screen_and_the_table(void) {
    int feats = np_feats;
    np_feats |= PF_FULLSCREEN;
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    np_full = 1;                                          /* the platform made it full screen */
    table_open("t1");
    table_close();
    CHECK(np_full == 1);
    np_full = 0;
    table_open("t2");
    CHECK(table_key('f', 0, 0) == 1 && np_full == 1);     /* the table's own key */
    table_close();
    CHECK(np_full == 0);
    table_open("t3");
    CHECK(table_key('f', 0, 0) == 1 && np_full == 1);
    CHECK(table_key(PN_K_ESC, 0, 0) == 1 && np_full == 0);   /* Escape leaves it, which the platform sees as used */
    table_close();
    np_feats = feats;
}

/* The Rummy Tile layout kept for each table: only the last 8 tables keep one, and a table that is saved again counts as the newest. */
static void kept_layouts(void) {
    char v[64], k[24];
    int i;
    for (i = 1; i <= 10; i++) {
        s_fmt(k, sizeof k, "t%d", i);
        table_open(k);
        tb_store_set("rtlayout", "1|0");
        tb_store_recent("rtlayout", 8);
        table_close();
    }
    CHECK(pf_store_get("rtlayout:t1", v, sizeof v) < 0 && pf_store_get("rtlayout:t2", v, sizeof v) < 0);
    for (i = 3; i <= 10; i++) {
        s_fmt(k, sizeof k, "rtlayout:t%d", i);
        CHECK(pf_store_get(k, v, sizeof v) > 0);
    }
    CHECK(pf_store_get("rtlayout.recent", v, sizeof v) > 0 && !strcmp(v, "t3,t4,t5,t6,t7,t8,t9,t10"));
    table_open("t3");                                  /* the oldest is saved again, so t4 is the oldest now */
    tb_store_set("rtlayout", "1|1");
    tb_store_recent("rtlayout", 8);
    table_close();
    table_open("t11");
    tb_store_set("rtlayout", "1|0");
    tb_store_recent("rtlayout", 8);
    table_close();
    CHECK(pf_store_get("rtlayout:t4", v, sizeof v) < 0 && pf_store_get("rtlayout:t3", v, sizeof v) > 0 && pf_store_get("rtlayout:t11", v, sizeof v) > 0);
    CHECK(pf_store_get("rtlayout.recent", v, sizeof v) > 0 && !strcmp(v, "t5,t6,t7,t8,t9,t10,t3,t11"));
    CHECK(pf_store_get("rtlayout:t5", v, sizeof v) > 0);
}

/* Confetti falls for three seconds when the player wins a game, and for no one else. confetti_wins() reads the end of the game
 * as the table does, and a table played to its end shows whether the confetti started. */
static int ends_with(int tid, const char *players, const char *end_event) {
    char l[400];
    int fell;
    while (app_modal_open()) { pn_key(PN_K_ESC, 0, 0); pn_frame(); }
    app_go("#/lobby");                                   /* leaves the table before */
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    s_fmt(l, sizeof l, "#/table/%d", tid);
    app_go(l);
    s_fmt(l, sizeof l, "TABLE %d backgammon/1 standard 2/2 playing %s turn=86400 bot=1\nOK\n", tid, players);
    feed(l);
    if (strncmp(players, "ann", 3)) feed("OK\n");                  /* the reply to WATCH */
    feed("CHATMODE MODE open\nOK 0\n");
    s_fmt(l, sizeof l, "EVENT %d 1 JOIN 0 ann\nEVENT %d 2 JOIN 1 bot\nEVENT %d 3 START\nEVENT %d 4 NEXT 0\n", tid, tid, tid, tid);
    feed(l);
    feed_board(tid, 5, "P 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nS Your move\n", "OK 5\n");
    s_fmt(l, sizeof l, "TABLE %d backgammon/1 standard 2/2 playing %s turn=86400 bot=1\nOK\n", tid, players);
    feed(l);
    np_now += 2000;
    pn_frame();
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    np_now += 1000;
    pn_timer(T_POLL);
    s_fmt(l, sizeof l, "EVENT %d 6 %s\n", tid, end_event);
    feed(l);
    feed_board(tid, 7, "P 1 0 0 0 0 0 0 0 0 0 0 0 0\nP 13 0 0 0 0 0 0 0 0 0 0 0 0\nB 0 0\nO 15 0\nC 1 -\nW -\nQ over\nS Game over\n", "OK 7\n");
    np_now += 500;
    pn_frame();
    np_now += 2000;
    pn_frame();
    pn_frame();
    CHECK(tb_over());
    fell = confetti_active(np_now);
    while (pn_proto_waiting()) feed("OK\n");
    return fell;
}
static void win_confetti(void) {
    int i, base, with, drawn;
    const gx_stats *st;
    /* what an end of the game says */
    CHECK(confetti_wins("END\twin\t0\t1\tsingle", 0) && confetti_wins("END\twin\t1\t3", 1));
    CHECK(!confetti_wins("END\twin\t1\t1\tsingle", 0));            /* the other player won */
    CHECK(!confetti_wins("END\tdraw\t1", 0) && !confetti_wins("END\ttimeout\t1", 0) && !confetti_wins("END\tabandoned", 0));
    CHECK(!confetti_wins("END\twin\t0\t1", -1) && !confetti_wins("END\twin\t-\t1", 0));      /* a watcher wins nothing */
    CHECK(!confetti_wins("CHAT\t0\twin", 0) && !confetti_wins("", 0) && !confetti_wins("END", 0));
    /* the table, as ann (seat 0) */
    A.less_motion = 0;
    CHECK(ends_with(31, "ann,bot", "END win 0 1 single"));            /* a win */
    CHECK(!ends_with(32, "ann,bot", "END win 1 1 single"));           /* a loss */
    CHECK(!ends_with(33, "ann,bot", "END draw 1"));                   /* a draw */
    CHECK(!ends_with(34, "cat,bot", "END win 0 1 single"));           /* a table ann only watches */
    A.less_motion = 1;
    CHECK(!ends_with(35, "ann,bot", "END win 0 1 single"));           /* a win, with less motion: the plain message only */
    CHECK(strstr(np_mirror, "Game over") != 0 || tb_over());
    A.less_motion = 0;
    /* it lasts three seconds, once, and a table that is opened again does not start it again */
    CHECK(ends_with(36, "ann,bot", "END win 0 1 single"));
    CHECK(confetti_active(np_now) && !confetti_active(np_now + CONFETTI_MS + 1));
    app_go("#/lobby");
    pn_frame();
    app_go("#/table/36");
    pn_frame();
    CHECK(!confetti_active(np_now));
    /* it is drawn with a few calls and never more than its cap, however many frames pass */
    CHECK(confetti_pieces() <= CONFETTI_MAX);
    confetti_start(np_now);
    np_now += 200;
    pn_frame();
    base = (int)gx_stats_last()->rect_calls;
    for (i = 0; i < 4; i++) { np_now += 500; pn_frame(); }
    st = gx_stats_last();
    with = (int)st->rect_calls;
    drawn = confetti_draw(np_now);
    CHECK(drawn > 0 && drawn <= confetti_pieces());
    CHECK(with - base < 4 * CONFETTI_MAX);
    np_now += CONFETTI_MS;
    CHECK(confetti_draw(np_now) == 0);
    app_go("#/lobby");
    pn_frame();
    while (pn_proto_waiting()) feed("OK\n");
    CHECK(gl_errors == 0);
}

int main(void) {
    strings();
    lists();
    colors();
    connecting();
    motd_window();
    table();
    chat_commands();
    table_fills_while_opening();
    lost_lines();
    opponent_turn();
    chat_follows();
    chat_modes();
    safety();
    settings_choices();
    invitation_mail();
    server_started_over();
    stack_numbers();
    win_confetti();
    coming_soon();
    agreement();
    slow_frames();
    budgets();
    texture_sizes();
    detail_change();
    tile_faces();
    tables_in_turn();
    dirty_rectangles();
    card_limits();
    kept_key();
    links_from_the_server();
    settings_load();
    field_behind_a_window();
    readout_in_the_corner();
    full_screen_and_the_table();
    kept_layouts();
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("ok\n");
    return 0;
}
