/* Tests of the Mac OS 9 platform's logic (macos9/): the keys, the timers, the preferences, the line handling of the
 * connection, the character set and the opening of links. The network under the connection is a fake that records what is sent. */
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/text.h"
#include "../macos9/logic.h"
#include "../macos9/openurl.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- a fake network ---- */
static int net_state, open_fails, opened, closed, send_room = 1000000, send_error, recv_closed;
static char net_host[64];
static int net_port;
static char sent[4096];
static long nsent;
static char pending[4096];
static long npending;

static int fake_open(const char *host, int port) {
    strcpy(net_host, host); net_port = port; opened++;
    if (open_fails) return -1;
    net_state = PM_NET_CONNECTING;
    return 0;
}
static int fake_state(void) { return net_state; }
static long fake_send(const char *bytes, long n) {
    if (send_error) return -1;
    if (n > send_room) n = send_room;
    send_room -= (int)n;
    memcpy(sent + nsent, bytes, (size_t)n);
    nsent += n;
    return n;
}
static long fake_recv(char *bytes, long max) {
    long n = npending < max ? npending : max;
    if (n == 0) return recv_closed ? -1 : 0;
    memcpy(bytes, pending, (size_t)n);
    memmove(pending, pending + n, (size_t)(npending - n));
    npending -= n;
    return n;
}
static void fake_close(void) { closed++; }
static const pm_transport fake = { fake_open, fake_state, fake_send, fake_recv, fake_close };

static int ups, downs;
static char got[4096];
static int ngot;
static void on_up(void) { ups++; }
static void on_bytes(const char *b, int n) { memcpy(got + ngot, b, (size_t)n); ngot += n; }
static void on_down(void) { downs++; }
static char noted[300];
static void on_note(const char *text) { strcpy(noted, text); }
static const pm_conn_events events = { on_up, on_bytes, on_down, on_note };

static void reset_net(void) {
    net_state = PM_NET_DOWN; open_fails = 0; opened = closed = 0; send_room = 1000000; send_error = 0; recv_closed = 0;
    nsent = 0; npending = 0; ups = downs = 0; ngot = 0; sent[0] = 0; noted[0] = 0;
    pm_conn_init(&fake, &events);
}

static void test_keys(void) {
    int m;
    CHECK(pm_key('a', 0, 0, &m) == 'a' && m == 0);
    CHECK(pm_key('A', 0, PM_SHIFT, &m) == 'A' && m == PN_SHIFT);
    CHECK(pm_key('c', 8, PM_CMD, &m) == 'c' && m == PN_CMD);
    CHECK(pm_key(0x0D, 0x24, 0, &m) == PN_K_ENTER);
    CHECK(pm_key(0x03, 0x4C, 0, &m) == PN_K_ENTER);
    CHECK(pm_key(0x1B, 0x35, 0, &m) == PN_K_ESC);
    CHECK(pm_key(0x09, 0x30, PM_SHIFT, &m) == PN_K_TAB && m == PN_SHIFT);
    CHECK(pm_key(0x08, 0x33, 0, &m) == PN_K_BACK);
    CHECK(pm_key(0x7F, 0x75, 0, &m) == PN_K_DEL);
    CHECK(pm_key(0x1C, 0x7B, 0, &m) == PN_K_LEFT);
    CHECK(pm_key(0x1D, 0x7C, 0, &m) == PN_K_RIGHT);
    CHECK(pm_key(0x1E, 0x7E, 0, &m) == PN_K_UP);
    CHECK(pm_key(0x1F, 0x7D, 0, &m) == PN_K_DOWN);
    CHECK(pm_key(0x0B, 0x74, 0, &m) == PN_K_PGUP);
    CHECK(pm_key(0x0C, 0x79, 0, &m) == PN_K_PGDN);
    CHECK(pm_key(0x01, 0x73, 0, &m) == PN_K_HOME);
    CHECK(pm_key(0x04, 0x77, 0, &m) == PN_K_END);
    CHECK(pm_key(' ', 0x31, 0, &m) == ' ');
    CHECK(pm_key(0xA5, 0x14, PM_OPTION, &m) == 0 && m == PN_ALT);     /* a symbol made with Option is not a key */
    CHECK(pm_key(0x01, 0x00, PM_CONTROL, &m) == 0 && m == PN_CTRL);
    CHECK(pm_key(0x7E, 0x32, 0, &m) == '~');
}

static void test_timers(void) {
    CHECK(pm_timer_wait(0) < 0);
    pm_timer_set(5, 100);
    pm_timer_set(7, 50);
    pm_timer_set(5, 200);                                   /* the same id replaces the first */
    CHECK(pm_timer_wait(10) == 40);
    CHECK(pm_timer_pop(40) == -1);
    CHECK(pm_timer_pop(60) == 7);
    CHECK(pm_timer_pop(60) == -1);
    CHECK(pm_timer_wait(250) == 0);
    CHECK(pm_timer_pop(250) == 5);
    CHECK(pm_timer_wait(250) < 0);
    pm_timer_set(1000, 1);                                  /* an id out of range is ignored */
    CHECK(pm_timer_wait(0) < 0);
}

static void test_store(void) {
    char v[64], file[2048], big[1300];
    long n;
    pm_store_clear();
    CHECK(pm_store_get("sound", v, sizeof v) == -1);
    CHECK(pm_store_set("sound", "off") == 1);
    CHECK(pm_store_set("sound", "off") == 0);               /* the same value changes nothing */
    CHECK(pm_store_get("sound", v, sizeof v) == 3 && !strcmp(v, "off"));
    CHECK(pm_store_get("sound", v, 3) == 2 && !strcmp(v, "of"));   /* cut to the room given */
    CHECK(pm_store_set("key", "abc.def\\x\nline") == 1);
    CHECK(pm_store_set("detail", "high") == 1);
    n = pm_store_encode(file, sizeof file);
    CHECK(n > 0);
    CHECK(pm_store_encode(file, 4) == -1);
    pm_store_clear();
    CHECK(pm_store_get("sound", v, sizeof v) == -1);
    pm_store_decode(file, n);
    CHECK(pm_store_get("sound", v, sizeof v) == 3 && !strcmp(v, "off"));
    CHECK(pm_store_get("key", v, sizeof v) > 0 && !strcmp(v, "abc.def\\x\nline"));
    CHECK(pm_store_get("detail", v, sizeof v) == 4 && !strcmp(v, "high"));
    CHECK(pm_store_set("sound", 0) == 1);                   /* a null value removes the key */
    CHECK(pm_store_get("sound", v, sizeof v) == -1);
    CHECK(pm_store_set("sound", 0) == 0);
    /* a file with stray lines and a CR LF ending is read as far as it makes sense */
    pm_store_decode("junk\r\nmotion=less\r\n=nokey\r\nlast=1", 36);
    CHECK(pm_store_get("motion", v, sizeof v) == 4 && !strcmp(v, "less"));
    CHECK(pm_store_get("last", v, sizeof v) == 1);
    CHECK(pm_store_get("junk", v, sizeof v) == -1);
    memset(big, 'x', sizeof big - 1); big[sizeof big - 1] = 0;
    CHECK(pm_store_set("big", big) == 1);                   /* a long value is cut, not refused */
    CHECK(pm_store_get("big", file, sizeof file) == 1023);
    pm_store_clear();
}

static void test_server_text(void) {
    char h[64];
    int p;
    CHECK(pm_parse_server("example.org", h, sizeof h, &p) && !strcmp(h, "example.org") && p == 6501);
    CHECK(pm_parse_server("  10.0.2.2:6502 ", h, sizeof h, &p) && !strcmp(h, "10.0.2.2") && p == 6502);
    CHECK(pm_parse_server("a-b_c.d:65535", h, sizeof h, &p) && p == 65535);
    CHECK(!pm_parse_server("", h, sizeof h, &p));
    CHECK(!pm_parse_server("   ", h, sizeof h, &p));
    CHECK(!pm_parse_server("host:", h, sizeof h, &p));
    CHECK(!pm_parse_server(":6501", h, sizeof h, &p));
    CHECK(!pm_parse_server("host:0", h, sizeof h, &p));
    CHECK(!pm_parse_server("host:65536", h, sizeof h, &p));
    CHECK(!pm_parse_server("host:12:34", h, sizeof h, &p));
    CHECK(!pm_parse_server("ho st", h, sizeof h, &p));
    CHECK(!pm_parse_server("http://host", h, sizeof h, &p));
    CHECK(!pm_parse_server("example.org", h, 5, &p));       /* too long for the room given */
}

static void test_connection(void) {
    reset_net();
    CHECK(!pm_conn_has_server());
    pm_conn_set_server("10.0.2.2:6501");
    CHECK(pm_conn_has_server());

    /* connecting: nothing is sent and nothing is up until the network says so */
    pm_conn_open();
    CHECK(opened == 1 && !strcmp(net_host, "10.0.2.2") && net_port == 6501);
    pm_conn_idle(0);
    CHECK(ups == 0 && !pm_conn_is_up() && nsent == 0);
    net_state = PM_NET_UP;
    pm_conn_idle(10);
    CHECK(ups == 1 && pm_conn_is_up());
    CHECK(nsent == 13 && !memcmp(sent, "PARLORNET/1\r\n", 13));                     /* the opening line, with CR LF */

    /* every line ends the same way, and a TAB inside one is kept */
    pm_conn_send("SIGNIN\tann\tcaps=tsyim");
    pm_conn_idle(20);
    CHECK(!memcmp(sent + 13, "SIGNIN\tann\tcaps=tsyim\r\n", 24));
    nsent = 0;

    /* a network that takes a few bytes at a time gets the rest on the next calls, in order */
    send_room = 5;
    pm_conn_send("LIST");
    pm_conn_send("WHO");
    pm_conn_idle(30);
    CHECK(nsent == 5);
    send_room = 4;
    pm_conn_idle(40);
    CHECK(nsent == 9);
    send_room = 1000000;
    pm_conn_idle(60);
    CHECK(nsent == 11 && !memcmp(sent, "LIST\r\nWHO\r\n", 11));

    /* what is read goes to the core as it comes, in whatever pieces */
    memcpy(pending, "PARLORNET/1\tx\r\nOK\r\n", 19); npending = 19;
    pm_conn_idle(70);
    CHECK(ngot == 19 && !memcmp(got, "PARLORNET/1\tx\r\nOK\r\n", 19));

    /* the server closing the connection is one pn_conn_down */
    recv_closed = 1;
    pm_conn_idle(80);
    CHECK(downs == 1 && !pm_conn_is_up() && closed >= 1);
    pm_conn_idle(90);
    CHECK(downs == 1);
    CHECK(pm_conn_error()[0] != 0);

    /* closing it ourselves is one pn_conn_down too, and a line sent after that goes nowhere */
    reset_net();
    pm_conn_set_server("example.org");
    pm_conn_open();
    net_state = PM_NET_UP;
    pm_conn_idle(0);
    nsent = 0;
    pm_conn_close();
    pm_conn_send("LATE");
    pm_conn_idle(1);
    CHECK(downs == 1 && nsent == 0 && !pm_conn_is_up());
    CHECK(net_port == 6501);

    /* a refused connection, one that cannot start, one that never answers, and no address at all */
    reset_net();
    pm_conn_set_server("example.org");
    pm_conn_open();
    net_state = PM_NET_DOWN;
    pm_conn_idle(0);
    CHECK(downs == 1 && ups == 0);
    reset_net();
    pm_conn_set_server("example.org");
    open_fails = 1;
    pm_conn_open();
    pm_conn_idle(0);
    CHECK(downs == 1 && ups == 0);
    reset_net();
    pm_conn_set_server("example.org");
    pm_conn_open();
    pm_conn_idle(1000);
    pm_conn_idle(20000);
    CHECK(downs == 0);
    pm_conn_idle(40000);
    CHECK(downs == 1 && ups == 0);
    reset_net();
    pm_conn_set_server("not an address");
    pm_conn_open();
    pm_conn_idle(0);
    CHECK(downs == 1 && opened == 0);

    /* a sending error closes it */
    reset_net();
    pm_conn_set_server("example.org");
    pm_conn_open();
    net_state = PM_NET_UP;
    send_error = 1;
    pm_conn_idle(0);
    CHECK(ups == 1 && downs == 1);
}

static void test_characters(void) {
    int c;
    CHECK(pm_macroman('A') == 'A');
    CHECK(pm_macroman(0x2026) == 0xC9);          /* the ellipsis */
    CHECK(pm_macroman(0x2013) == 0xD0);          /* the en dash */
    CHECK(pm_macroman(0x2022) == 0xA5);          /* the bullet */
    CHECK(pm_macroman(0x00B0) == 0xA1);          /* the degree sign */
    CHECK(pm_macroman(0x00B7) == 0xE1);          /* the middle dot */
    CHECK(pm_macroman(0x00D7) == -1);            /* the multiplication sign has no Mac Roman code */
    CHECK(pm_macroman(0x2713) == -1);
    for (c = 0x80; c < 0x100; c++) CHECK(pm_macroman(pm_unicode((unsigned char)c)) == c);
}

/* the name of the server is looked up while the program goes on */
static void test_lookup(void) {
    reset_net();
    pm_conn_set_server("parlornet.org");
    pm_conn_open();
    net_state = PM_NET_RESOLVING;
    pm_conn_idle(0);
    CHECK(!strcmp(noted, "Looking up parlornet.org" TX_ELLIPSIS) && ups == 0 && downs == 0 && !pm_conn_is_up());
    pm_conn_idle(15000);
    CHECK(downs == 0);
    /* the lookup ends and the connection starts: the time to connect counts from there */
    net_state = PM_NET_CONNECTING;
    pm_conn_idle(25000);
    CHECK(!strcmp(noted, "Connecting to parlornet.org" TX_ELLIPSIS) && downs == 0);
    pm_conn_idle(50000);
    CHECK(downs == 0);
    pm_conn_idle(56000);
    CHECK(downs == 1 && !strcmp(noted, "The server did not answer."));
    /* a name that is not found says so, and the player can try again */
    reset_net();
    pm_conn_set_server("parlornet.org");
    pm_conn_open();
    net_state = PM_NET_RESOLVING;
    pm_conn_idle(0);
    net_state = PM_NET_NAME_FAILED;
    pm_conn_idle(100);
    CHECK(downs == 1 && !strcmp(noted, "Cannot find parlornet.org. Check the network connection."));
    CHECK(!strcmp(pm_conn_error(), noted));
    net_state = PM_NET_DOWN;
    pm_conn_open();
    CHECK(opened == 2 && !pm_conn_is_up());
    /* a lookup that takes too long ends the same way */
    reset_net();
    pm_conn_set_server("parlornet.org");
    pm_conn_open();
    net_state = PM_NET_RESOLVING;
    pm_conn_idle(0);
    pm_conn_idle(19000);
    CHECK(downs == 0);
    pm_conn_idle(21000);
    CHECK(downs == 1 && !strcmp(noted, "Cannot find parlornet.org. Check the network connection."));
    /* a number needs no lookup */
    reset_net();
    pm_conn_set_server("10.0.2.2");
    pm_conn_open();
    pm_conn_idle(0);
    CHECK(noted[0] == 0);
}

/* what the driver watches: the front window, a menu, and the size and bounding box of the visible region, looked at every 30 ms */
static void test_watch(void) {
    static const unsigned char finder[] = "\006Finder", play[] = "\015ParlorNetPlay";
    pm_view a, b;
    pm_watch w;
    pm_watch_run r;
    char text[300];
    long t = 1000;
    memset(&a, 0, sizeof a);
    a.front = 1000; a.left = 77; a.top = 44; a.width = 1280; a.height = 830;
    a.vis_size = 10; a.vis_top = 44; a.vis_left = 77; a.vis_bottom = 874; a.vis_right = 1357;
    memset(&w, 0, sizeof w);
    CHECK(pm_watch_look(&w, &a, 0, t, 0, play) == 0 && w.samples == 0);          /* nothing before the first swap */
    pm_watch_baseline(&w, &a);
    CHECK(pm_watch_look(&w, &a, 0, t, 0, play) == 0 && w.samples == 1 && w.any == 0);
    b = a;
    b.front = 2000;
    CHECK(pm_watch_look(&w, &b, 0, t, 0, finder) == PM_WATCH_FRONT);
    CHECK(pm_watch_look(&w, &a, 1, t, 0, play) == PM_WATCH_MENU);
    b = a;
    b.vis_size = 24;                                                  /* another window cut a notch out of the region */
    CHECK(pm_watch_look(&w, &b, 0, t, 0, play) == PM_WATCH_REGION);
    b = a;
    b.vis_bottom = 870;
    CHECK(pm_watch_look(&w, &b, 0, t, 0, play) == PM_WATCH_REGION);
    b = a;
    b.front = 2000; b.vis_left = 100;
    CHECK(pm_watch_look(&w, &b, 1, t, 0, play) == (PM_WATCH_FRONT | PM_WATCH_MENU | PM_WATCH_REGION));
    CHECK(w.samples == 6 && w.front == 2 && w.menu == 2 && w.region == 3 && w.any == 5);
    /* a swap takes what the window is then as the thing to compare with, and the run of differences ends at the next look */
    pm_watch_baseline(&w, &b);
    CHECK(w.runs == 1 && !pm_watch_next(&w, &r));
    CHECK(pm_watch_look(&w, &b, 0, t + 2, 0, play) == 0);
    CHECK(pm_watch_next(&w, &r) && r.looks == 5 && r.bits == 7 && r.front == 2000 && r.base_front == 1000 && !strcmp(r.app, "Finder"));
    CHECK(!pm_watch_next(&w, &r));
    CHECK(w.shown == 1 && w.longest == 150);
    /* runs of one look (30 ms) are not long enough for the driver to show the window's pixels; two looks are */
    memset(&w, 0, sizeof w);
    pm_watch_baseline(&w, &a);
    b = a; b.front = 3000;
    pm_watch_look(&w, &b, 0, t, 0, finder);
    pm_watch_look(&w, &a, 0, t + 2, 0, play);
    pm_watch_look(&w, &b, 0, t + 4, PM_WATCH_IN_UPDATE, finder);
    pm_watch_look(&w, &b, 0, t + 6, 0, finder);
    pm_watch_look(&w, &a, 0, t + 8, 0, play);
    CHECK(w.runs == 2 && w.shown == 1 && w.longest == 60);
    CHECK(pm_watch_next(&w, &r) && r.looks == 1 && r.start == t);
    pm_watch_run_text(&r, text, sizeof text);
    CHECK(strstr(text, "30 ms") && strstr(text, "Finder running") && !strstr(text, "long enough"));
    CHECK(pm_watch_next(&w, &r) && r.looks == 2 && r.start == t + 4 && r.end == t + 6 && (r.flags & PM_WATCH_IN_UPDATE));
    pm_watch_run_text(&r, text, sizeof text);
    CHECK(strstr(text, "60 ms") && strstr(text, "front window bb8 (was 3e8)") && strstr(text, "update") && strstr(text, "long enough"));
    pm_watch_text(&w, t + 8 + 600, text, sizeof text);
    CHECK(strstr(text, "3 of 5 looks differed (front 3, menu 0, region 0)\nruns of them: 2, 1 of 50 ms or more, longest 60 ms, the last 10 s ago"));
    /* the runs are a ring: the oldest are lost when the program does not take them */
    memset(&w, 0, sizeof w);
    pm_watch_baseline(&w, &a);
    {
        int i;
        for (i = 0; i < PM_WATCH_RUNS + 5; i++) { pm_watch_look(&w, &b, 0, i * 2, 0, 0); pm_watch_look(&w, &a, 0, i * 2 + 1, 0, 0); }
        CHECK(pm_watch_next(&w, &r) && r.start == 10 && r.app[0] == 0);
        for (i = 1; i < PM_WATCH_RUNS; i++) CHECK(pm_watch_next(&w, &r));
        CHECK(!pm_watch_next(&w, &r));
    }
    /* the context is told about the window only when its size, place or visible region changed, not for the front window */
    b = a;
    CHECK(pm_view_same(&a, &b));
    b.front = 5;
    CHECK(pm_view_same(&a, &b));
    b = a; b.left = 78;
    CHECK(!pm_view_same(&a, &b));
    b = a; b.width = 1279;
    CHECK(!pm_view_same(&a, &b));
    b = a; b.height = 800;
    CHECK(!pm_view_same(&a, &b));
    b = a; b.vis_size = 20;
    CHECK(!pm_view_same(&a, &b));
    b = a; b.vis_right = 1300;
    CHECK(!pm_view_same(&a, &b));
}

/* UTF-8 to the Mac Roman that QuickDraw's text is in, and the bytes that the core's own text is made of */
static void test_text(void) {
    static const struct { const char *in; const char *out; } T[] = {
        {"plain", "plain"},
        {"a\xE2\x80\xA6", "a\xC9"},                          /* the ellipsis */
        {"\xE2\x80\x98x\xE2\x80\x99", "\xD4x\xD5"},        /* single curly quotes */
        {"\xE2\x80\x9Cx\xE2\x80\x9D", "\xD2x\xD3"},        /* double curly quotes */
        {"1\xE2\x80\x93" "2", "1\xD0" "2"},                 /* the en dash */
        {"1\xE2\x80\x94" "2", "1\xD1" "2"},                 /* the em dash */
        {"\xE2\x80\xA2", "\xA5"},                           /* the bullet */
        {"90\xC2\xB0", "90\xA1"},                            /* the degree sign */
        {"\xC2\xB7", "\xE1"},                                /* the middle dot */
        {"caf\xC3\xA9", "caf\x8E"},                          /* an accented letter that Mac Roman has */
        {"\xC3\x84\xC3\x96\xC3\x9C", "\x80\x85\x86"},   /* more of them */
        {"\xC2\xA0", "\xCA"},                                /* the no-break space */
        {"2\xC3\x97" "3", "2x3"},                           /* the multiplication sign: no Mac Roman code */
        {"\xE2\x88\x92", "-"},                               /* the minus sign */
        {"\xE2\x9C\x93", "*"},                               /* the check mark */
        {"\xE2\x96\xB6\xE2\x97\x80\xE2\x96\xBC\xE2\x96\xB2", "><v^"},    /* the triangles */
        {"\xE2\x86\x90\xE2\x86\x92", "<--> "},          /* arrows, see below */
        {"\xC5\xA0\xC5\xBE", "Sz"},                         /* letters of Latin Extended-A: the nearest ASCII letter */
        {"e\xCC\x81", "e"},                                   /* an accent on its own is left out */
        {"a\xC2\xADz", "az"},                                 /* a soft hyphen is left out */
        {"\xFFx", "?x"},                                       /* a byte that starts no sequence */
        {"\xE2\x80", "?\x3F"},                               /* a cut sequence */
        {"\xC0\x80", "??"},                                   /* an overlong one */
        {"\xED\xA0\x80", "???"},                             /* a surrogate */
        {"\xF4\x90\x80\x80", "????"},                       /* past U+10FFFF */
        {"\xE4\xB8\xAD", "?"},                               /* a character with no stand-in: one ?, not three */
        {0, 0}};
    int i;
    char out[64];
    for (i = 0; T[i].in; i++) {
        pm_utf8_to_macroman(T[i].in, out, sizeof out);
        if (i == 16) { CHECK(!strncmp(out, "<-", 2) && !strncmp(out + 2, "->", 2)); continue; }
        if (strcmp(out, T[i].out)) { fails++; printf("FAIL text %d: got \"%s\"\n", i, out); }
    }
    /* the room is kept: a short buffer is cut, with its NUL */
    CHECK(pm_utf8_to_macroman("abcdef", out, 4) == 3 && !strcmp(out, "abc"));
    CHECK(pm_utf8_to_macroman("a\xC3\x97z", out, 3) == 2 && !strcmp(out, "ax"));
    CHECK(pm_utf8_to_macroman("", out, sizeof out) == 0 && out[0] == 0);
    /* the core's own byte codes, which is what the connect screen's messages are made of, are the marks it draws and map to
     * Mac Roman or to a shape (core/text.c gives the platform these characters) */
    CHECK(!strcmp(PM_ELLIPSIS, TX_ELLIPSIS));
    {
        static const unsigned core_marks[TX_EXTRA] = {0x2026, 0x2013, 0x2022, 0x00D7, 0x2212, 0x2713, 0x25B6, 0x2605, 0x25C0, 0x25BC,
                                                      0x25B2, 0x00B0, 0x00B7};
        for (i = 0; i < TX_EXTRA; i++) CHECK(pm_macroman(core_marks[i]) >= 0 || pm_shape_advance(core_marks[i]) > 0);
    }
    /* the status messages that the program gives the core carry the core's ellipsis byte, and nothing past ASCII besides */
    {
        const unsigned char *q = (const unsigned char *)noted;
        reset_net();
        pm_conn_set_server("parlornet.org");
        pm_conn_open();
        net_state = PM_NET_RESOLVING;
        pm_conn_idle(0);
        for (q = (const unsigned char *)noted; *q; q++) CHECK(*q < 0x80 || *q == 0x80);
        CHECK(noted[strlen(noted) - 1] == (char)0x80);
    }
}

/* Each shape drawn again as a picture from its runs, '#' for black, '.' for white and ' ' for clear. Returns its width and height. */
static void shape_picture(int shape, char pic[20][21], int *w, int *h, int *hx, int *hy) {
    pm_run runs[PM_SHAPE_RUNS];
    int n, i, x;
    memset(pic, ' ', 20 * 21);
    *w = *h = 0;
    n = pm_shape_runs(shape, runs, PM_SHAPE_RUNS, hx, hy);
    CHECK(n < PM_SHAPE_RUNS);                                           /* every run fits, none is cut off */
    for (i = 0; i < n; i++) {
        for (x = runs[i].x; x < runs[i].x + runs[i].w; x++) {
            CHECK(x < 20 && runs[i].y < 20 && pic[runs[i].y][x] == ' ');      /* no pixel twice */
            if (x < 20 && runs[i].y < 20) pic[runs[i].y][x] = runs[i].white ? '.' : '#';
        }
        if (runs[i].x + runs[i].w > *w) *w = runs[i].x + runs[i].w;
        if (runs[i].y + 1 > *h) *h = runs[i].y + 1;
    }
}

static char pixel_at(char pic[20][21], int x, int y) { return x < 0 || y < 0 || x >= 20 || y >= 20 ? ' ' : pic[y][x]; }

/* The shapes as the system's are: at most 16 pixels wide and 17 high, the hot spot on a pixel that is drawn, the white of a hand
 * closed in by black on every side, and every black pixel of the arrow, the I-beam and the crosshair edged with white or black,
 * so that each shows on a dark frame as on a light one. */
static void test_shape_pictures(void) {
    static const int all[] = {PF_CUR_DEFAULT, PF_CUR_POINTER, PF_CUR_GRAB, PF_CUR_GRABBING, PF_CUR_AIM, PF_CUR_TEXT};
    static const int hands[] = {PF_CUR_POINTER, PF_CUR_GRAB, PF_CUR_GRABBING};
    static const int edged[] = {PF_CUR_DEFAULT, PF_CUR_AIM, PF_CUR_TEXT};
    char pic[20][21];
    int k, x, y, w, h, hx, hy;
    for (k = 0; k < 6; k++) {
        shape_picture(all[k], pic, &w, &h, &hx, &hy);
        CHECK(w >= 7 && w <= 16 && h >= 12 && h <= 17);
        CHECK(hx >= 0 && hx < w && hy >= 0 && hy < h);
        if (all[k] != PF_CUR_AIM) CHECK(pic[hy][hx] != ' ');     /* the crosshair's hot spot is the gap in its middle */
    }
    for (k = 0; k < 3; k++) {
        shape_picture(hands[k], pic, &w, &h, &hx, &hy);
        if (hands[k] != PF_CUR_POINTER) CHECK(pic[hy][hx] == '.');      /* the open and the closed hand hold by the palm */
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                if (pic[y][x] == '.')
                    CHECK(pixel_at(pic, x - 1, y) != ' ' && pixel_at(pic, x + 1, y) != ' ' && pixel_at(pic, x, y - 1) != ' ' &&
                          pixel_at(pic, x, y + 1) != ' ');
    }
    for (k = 0; k < 3; k++) {
        shape_picture(edged[k], pic, &w, &h, &hx, &hy);
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                if (pic[y][x] == '#')
                    CHECK(pixel_at(pic, x - 1, y) != ' ' || pixel_at(pic, x + 1, y) != ' ' || pixel_at(pic, x, y - 1) != ' ' ||
                          pixel_at(pic, x, y + 1) != ' ');
    }
    /* the arrow is black with a white edge, and its tip is the hot spot */
    shape_picture(PF_CUR_DEFAULT, pic, &w, &h, &hx, &hy);
    CHECK(hx == 1 && hy == 1 && pic[1][1] == '#' && pic[0][0] == '.' && pic[0][1] == '.' && pic[1][0] == '.');
    /* the open hand: along the row above where the fingers meet, the thumb and four fingers are white, each with black between */
    shape_picture(PF_CUR_GRAB, pic, &w, &h, &hx, &hy);
    {
        int fingers = 0;
        for (x = 0; x < w; x++) if (pic[7][x] == '.' && (x == 0 || pic[7][x - 1] == '#')) fingers++;
        CHECK(fingers == 5);
        /* the middle finger is the longest: the top row is its tip alone */
        for (x = 0; x < w; x++) if (pic[0][x] != ' ') CHECK(x == 7 || x == 8);
    }
    /* the closed hand is a fist: no finger stands up, and its hot spot is as far above the wrist as the open hand's */
    {
        int open_below, closed_below, fingers = 0;
        open_below = h - 1 - hy;
        shape_picture(PF_CUR_GRABBING, pic, &w, &h, &hx, &hy);
        closed_below = h - 1 - hy;
        CHECK(open_below == closed_below && hx == 8);
        CHECK(h <= 12);
        for (x = 0; x < w; x++) if (pic[2][x] == '.' && pixel_at(pic, x - 1, 2) == '#') fingers++;
        CHECK(fingers == 4);                                            /* four knuckles */
    }
    /* the pointing hand's tip is its hot spot, and only that finger stands up */
    shape_picture(PF_CUR_POINTER, pic, &w, &h, &hx, &hy);
    CHECK(hx == 4 && hy == 0 && pic[0][4] == '#' && pic[0][5] == '#');
    for (y = 1; y < 5; y++) for (x = 0; x < w; x++) if (pic[y][x] == '.') CHECK(x == 4 || x == 5);
    /* the I-beam and the crosshair have their hot spot in the middle */
    shape_picture(PF_CUR_TEXT, pic, &w, &h, &hx, &hy);
    CHECK(hx == w / 2 && hy == h / 2);
    shape_picture(PF_CUR_AIM, pic, &w, &h, &hx, &hy);
    CHECK(hx == w / 2 && hy == h / 2);
}

/* the ring of events: repeats are one line, the oldest lines go, update events are counted by the minute */
static void test_evlog(void) {
    static char out[90000];
    int i;
    pm_evlog_clear();
    pm_evlog_add(100, "update", "our window");
    pm_evlog_repeat(101, "swap", "");
    pm_evlog_repeat(105, "swap", "");
    pm_evlog_repeat(109, "swap", "");
    pm_evlog_null();
    pm_evlog_add(110, "key", "code 14");
    pm_evlog_repeat(111, "swap", "");
    CHECK(pm_evlog_count() == 4);
    pm_evlog_text(out, sizeof out);
    CHECK(strstr(out, "100\tupdate\tour window\r") && strstr(out, "101\tswap\t (3 times, the last at 109)\r") &&
          strstr(out, "110\tkey\tcode 14\r111\tswap\t\r") && strstr(out, "1 null events not kept, 1 update events"));
    CHECK(pm_evlog_updates_within(100 + 3600, 3600) == 1 && pm_evlog_updates_within(100 + 3601, 3600) == 0);
    CHECK(pm_evlog_since_update(400) == 300);
    for (i = 0; i < 400; i++) pm_evlog_add(200 + i, i % 2 ? "update" : "activate", "x");
    CHECK(pm_evlog_count() == 300);
    pm_evlog_text(out, sizeof out);
    CHECK(strstr(out, "the last 300 lines of 404") && strstr(out, "\r300\tactivate\tx\r") && !strstr(out, "\r299\t"));
    CHECK(pm_evlog_since_update(600) == 1 && pm_evlog_updates_within(599, 60) == 31);
    /* a short buffer is cut at a whole line */
    CHECK(pm_evlog_text(out, 300) < 300 && out[strlen(out) - 1] == 13);
    pm_evlog_clear();
    CHECK(pm_evlog_count() == 0 && pm_evlog_since_update(10) == -1);
}

/* the screen's depth: what is changed and what it is called */
static void test_screen(void) {
    char text[120];
    CHECK(pm_screen_plan(16, 1, 1) == 0 && pm_screen_plan(32, 0, 0) == 0 && pm_screen_plan(24, 0, 0) == 0);
    CHECK(pm_screen_plan(8, 1, 1) == 16 && pm_screen_plan(8, 0, 1) == 32 && pm_screen_plan(8, 0, 0) == -1);
    CHECK(pm_screen_plan(1, 1, 0) == 16 && pm_screen_plan(4, 0, 0) == -1);
    CHECK(!strcmp(pm_screen_name(8), "256 colors") && !strcmp(pm_screen_name(16), "thousands of colors") &&
          !strcmp(pm_screen_name(32), "millions of colors"));
    CHECK(pm_format_ok(5, 5, 5) && pm_format_ok(8, 8, 8) && !pm_format_ok(3, 3, 2) && !pm_format_ok(0, 0, 0));
    pm_screen_text(16, 0, text, sizeof text);
    CHECK(!strcmp(text, "screen: thousands of colors, 16-bit"));
    pm_screen_text(16, 8, text, sizeof text);
    CHECK(!strcmp(text, "screen: thousands of colors, 16-bit (changed from 256 colors for this run)"));
    CHECK(strstr(PM_NEEDS_COLORS, "thousands of colors") && strstr(PM_NEEDS_COLORS, "Monitors"));
}

/* the system's cursors: the theme cursor and the classic stand-in for each shape, a shape as a 16 by 16 cursor, and how the
 * driver's answer is read */
static void test_system_cursors(void) {
    unsigned short data[16], mask[16];
    int hx, hy, k, y;
    static const int shapes[] = {PF_CUR_DEFAULT, PF_CUR_GRAB, PF_CUR_GRABBING, PF_CUR_AIM};
    CHECK(pm_theme_cursor(PF_CUR_DEFAULT) == 0 && pm_theme_cursor(PF_CUR_TEXT) == 4 && pm_theme_cursor(PF_CUR_AIM) == 5);
    CHECK(pm_theme_cursor(PF_CUR_GRABBING) == 8 && pm_theme_cursor(PF_CUR_GRAB) == 9 && pm_theme_cursor(PF_CUR_POINTER) == 10);
    CHECK(pm_classic_cursor(PF_CUR_DEFAULT) == 0 && pm_classic_cursor(PF_CUR_TEXT) == 1 && pm_classic_cursor(PF_CUR_AIM) == 2);
    CHECK(pm_classic_cursor(PF_CUR_GRAB) == -1 && pm_classic_cursor(PF_CUR_GRABBING) == -1);
    /* the arrow, the hands and the crosshair fit a classic cursor, and black is always inside the mask; the pointing hand and
     * the I-beam, which are 17 rows high, do not, and the I-beam has the system's own cursor resource instead */
    for (k = 0; k < 4; k++) {
        CHECK(pm_shape_cursor(shapes[k], data, mask, &hx, &hy) == 1);
        for (y = 0; y < 16; y++) CHECK((data[y] & ~mask[y]) == 0);
        CHECK(hx >= 0 && hx < 16 && hy >= 0 && hy < 16);
        if (shapes[k] != PF_CUR_AIM) CHECK(mask[hy] & (0x8000u >> hx));      /* the crosshair's hot spot is its gap */
    }
    CHECK(pm_shape_cursor(PF_CUR_POINTER, data, mask, &hx, &hy) == 0 && pm_shape_cursor(PF_CUR_TEXT, data, mask, &hx, &hy) == 0);
    /* the open hand's middle finger is the top row: two black pixels at 7 and 8 */
    pm_shape_cursor(PF_CUR_GRAB, data, mask, &hx, &hy);
    CHECK(data[0] == 0x0180 && mask[0] == 0x0180 && hx == 8 && hy == 8);
    /* the driver's answer */
    CHECK(pm_present_mode(0, -1) == PM_PRESENT_WINDOW);          /* another renderer */
    CHECK(pm_present_mode(1, 0) == PM_PRESENT_WINDOW);
    CHECK(pm_present_mode(1, 1) == PM_PRESENT_DIRECT);
    CHECK(pm_present_mode(1, -1) == PM_PRESENT_UNKNOWN);         /* an older plug-in left the value */
    CHECK(!strcmp(pm_present_name(PM_PRESENT_WINDOW), "window copy") && !strcmp(pm_present_name(PM_PRESENT_DIRECT), "direct copy") &&
          !strcmp(pm_present_name(PM_PRESENT_UNKNOWN), "unknown"));
}

/* ---- the pointer ---- */
static void test_pointer(void) {
    int shapes[] = {PF_CUR_DEFAULT, PF_CUR_POINTER, PF_CUR_GRAB, PF_CUR_GRABBING, PF_CUR_AIM, PF_CUR_TEXT}, k;
    for (k = 0; k < 6; k++) {
        pm_run runs[PM_SHAPE_RUNS];
        int hx = -1, hy = -1, n = pm_shape_runs(shapes[k], runs, PM_SHAPE_RUNS, &hx, &hy), i, black = 0, white = 0, maxx = 0, maxy = 0;
        CHECK(n > 4 && n < PM_SHAPE_RUNS);
        for (i = 0; i < n; i++) {
            CHECK(runs[i].w >= 1 && runs[i].x >= 0 && runs[i].y >= 0);
            if (runs[i].x + runs[i].w > maxx) maxx = runs[i].x + runs[i].w;
            if (runs[i].y + 1 > maxy) maxy = runs[i].y + 1;
            if (runs[i].white) white++; else black++;
        }
        CHECK(black > 0 && white > 0);
        CHECK(hx >= 0 && hx < maxx && hy >= 0 && hy < maxy && maxx <= 20 && maxy <= 20);
    }
    {
        /* the runs of every shape are in order along a row and do not overlap */
        pm_run runs[PM_SHAPE_RUNS];
        int hx, hy, n = pm_shape_runs(PF_CUR_GRAB, runs, PM_SHAPE_RUNS, &hx, &hy), i;
        for (i = 0; i < n; i++) CHECK(runs[i].x >= 0 && runs[i].y >= 0);
        for (i = 1; i < n; i++) if (runs[i].y == runs[i - 1].y) CHECK(runs[i].x >= runs[i - 1].x + runs[i - 1].w);
    }
    /* the program's own pointer shows only over the window's contents, with the program in front and the window active */
    CHECK(pm_own_pointer(1, 1, 1) == 1);
    CHECK(pm_own_pointer(0, 1, 1) == 0);          /* the program is in the background */
    CHECK(pm_own_pointer(1, 0, 1) == 0);          /* the window is not the active one: a dialog or another window is in front */
    CHECK(pm_own_pointer(1, 1, 0) == 0);          /* over the menu bar, the title bar or beyond the window */
}

/* ---- opening links ---- */
/* two fake openers, to show the order they are tried in and that the first that takes the link stops the others */
static int found_a = 1, found_b = 1, take_a, take_b, tried_a, tried_b, looked_a, looked_b;
static int fake_found_a(void) { looked_a++; return found_a; }
static int fake_found_b(void) { looked_b++; return found_b; }
static int fake_open_a(const char *u) { (void)u; tried_a++; return take_a; }
static int fake_open_b(const char *u) { (void)u; tried_b++; return take_b; }
const pm_opener pm_openers[] = { { "first", fake_found_a, fake_open_a }, { "second", fake_found_b, fake_open_b } };
const int pm_opener_count = 2;

static void reset_openers(int fa, int fb, int ta, int tb) {
    found_a = fa; found_b = fb; take_a = ta; take_b = tb;
    tried_a = tried_b = looked_a = looked_b = 0;
    pm_open_url_reset();
}

static void test_open_url(void) {
    char longurl[PM_URL_MAX + 40];
    char out[300];
    int i;
    /* only http and https, with something after the slashes, and printable ASCII with no space */
    CHECK(pm_url_ok("http://parlornet.org/"));
    CHECK(pm_url_ok("https://parlornet.org/welcome.htm"));
    CHECK(pm_url_ok("HTTP://Example.org:6500/a?b=c&d=e#f"));
    CHECK(pm_url_ok("HtTpS://x"));
    CHECK(!pm_url_ok(0));
    CHECK(!pm_url_ok(""));
    CHECK(!pm_url_ok("http://"));
    CHECK(!pm_url_ok("https://"));
    CHECK(!pm_url_ok("http:///etc"));
    CHECK(!pm_url_ok("ftp://example.org/"));
    CHECK(!pm_url_ok("file:///System Folder/"));
    CHECK(!pm_url_ok("file://localhost/x"));
    CHECK(!pm_url_ok("javascript:alert(1)"));
    CHECK(!pm_url_ok("mailto:someone@example.org"));
    CHECK(!pm_url_ok("telnet://parlornet.org:6501"));
    CHECK(!pm_url_ok("httpx://example.org/"));
    CHECK(!pm_url_ok("http:/example.org/"));
    CHECK(!pm_url_ok("example.org/"));
    CHECK(!pm_url_ok(" http://example.org/"));
    CHECK(!pm_url_ok("http://example.org/a b"));
    CHECK(!pm_url_ok("http://example.org/\tx"));
    CHECK(!pm_url_ok("http://example.org/a\r\nb"));
    CHECK(!pm_url_ok("http://example.org/caf\xC3\xA9"));          /* UTF-8 */
    CHECK(!pm_url_ok("http://example.org/caf\x8E"));              /* Mac Roman */
    CHECK(!pm_url_ok("http://example.org/\x7F"));
    /* the longest address is PM_URL_MAX characters */
    strcpy(longurl, "http://example.org/");
    for (i = (int)strlen(longurl); i < PM_URL_MAX; i++) longurl[i] = 'a';
    longurl[PM_URL_MAX] = 0;
    CHECK(pm_url_ok(longurl));
    longurl[PM_URL_MAX] = 'a';
    longurl[PM_URL_MAX + 1] = 0;
    CHECK(!pm_url_ok(longurl));

    /* the openers are asked once, in order, and a link goes to the first that takes it */
    reset_openers(1, 1, 1, 1);
    CHECK(pm_open_url_ready() == 1);
    CHECK(pm_open_url_ready() == 1 && looked_a == 1 && looked_b == 0);
    CHECK(pm_open_url("https://parlornet.org/") == 1);
    CHECK(tried_a == 1 && tried_b == 0 && !strcmp(pm_open_url_by(), "first"));
    reset_openers(1, 1, 0, 1);                                    /* the first fails, the second takes it */
    CHECK(pm_open_url("http://parlornet.org/") == 1);
    CHECK(tried_a == 1 && tried_b == 1 && !strcmp(pm_open_url_by(), "second"));
    reset_openers(0, 1, 1, 1);                                    /* the first found no way and is not tried */
    CHECK(pm_open_url_ready() == 1);
    CHECK(pm_open_url("http://parlornet.org/") == 1);
    CHECK(tried_a == 0 && tried_b == 1 && !strcmp(pm_open_url_by(), "second"));
    reset_openers(1, 1, 0, 0);                                    /* both fail */
    CHECK(pm_open_url("http://parlornet.org/") == 0 && tried_a == 1 && tried_b == 1 && !strcmp(pm_open_url_by(), ""));
    reset_openers(0, 0, 1, 1);                                    /* no way to open a link at all */
    CHECK(pm_open_url_ready() == 0);
    CHECK(pm_open_url("http://parlornet.org/") == 0 && tried_a == 0 && tried_b == 0);
    reset_openers(1, 1, 1, 1);                                    /* a refused address reaches no opener */
    CHECK(pm_open_url("file:///x") == 0 && pm_open_url("http://a b/") == 0 && tried_a == 0 && tried_b == 0);
    CHECK(!strcmp(pm_open_url_by(), ""));
    reset_openers(0, 0, 1, 1);
    CHECK(pm_open_url_ready() == 0);
    found_a = 1;                                                  /* the answer is kept until it is reset */
    CHECK(pm_open_url_ready() == 0);
    pm_open_url_reset();
    CHECK(pm_open_url_ready() == 1);

    /* the pages of the public parlor, and of one that the preferences name */
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "parlornet.org", "", "", out, sizeof out) == 22 && !strcmp(out, "https://parlornet.org/"));
    CHECK(pm_page_address(PM_PAGE_TERMS, "parlornet.org", "", "", out, sizeof out) == 31 && !strcmp(out, "https://parlornet.org/terms.htm"));
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "ParlorNet.ORG:6501", 0, 0, out, sizeof out) == 22 && !strcmp(out, "https://parlornet.org/"));
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "parlornet.org:7000", 0, 0, out, sizeof out) == -1);   /* another parlor */
    CHECK(pm_page_address(PM_PAGE_TERMS, "parlornet.org:7000", 0, 0, out, sizeof out) == -1);
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "games.example.org", "", "", out, sizeof out) == -1);
    CHECK(pm_page_address(PM_PAGE_TERMS, "games.example.org", "", "", out, sizeof out) == -1);
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "games.example.org", "https://games.example.org", "", out, sizeof out) > 0 &&
          !strcmp(out, "https://games.example.org/"));
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "games.example.org", "http://10.0.0.5:8080/parlor/", "", out, sizeof out) > 0 &&
          !strcmp(out, "http://10.0.0.5:8080/parlor/"));
    CHECK(pm_page_address(PM_PAGE_TERMS, "games.example.org", "https://games.example.org/", "", out, sizeof out) == -1);   /* no terms address given */
    CHECK(pm_page_address(PM_PAGE_TERMS, "games.example.org", "https://games.example.org/", "https://games.example.org/terms.htm", out, sizeof out) == 35 &&
          !strcmp(out, "https://games.example.org/terms.htm"));
    CHECK(pm_page_address(PM_PAGE_TERMS, "parlornet.org", "https://games.example.org/", "", out, sizeof out) == -1);        /* a web address of its own */
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "parlornet.org", "https://games.example.org/", "", out, sizeof out) > 0 &&
          !strcmp(out, "https://games.example.org/"));
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "games.example.org", "ftp://games.example.org/", "", out, sizeof out) == -1);    /* only http and https */
    CHECK(pm_page_address(PM_PAGE_TERMS, "games.example.org", "", "file:///terms.htm", out, sizeof out) == -1);
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "parlornet.org", "", "", out, 22) == -1);                                        /* no room for the end */
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "parlornet.org", "", "", out, 23) == 22);
    CHECK(pm_page_address(PM_PAGE_TERMS, "parlornet.org", "", "", out, 31) == -1);
    CHECK(pm_page_address(PM_PAGE_TERMS, "parlornet.org", "", "", out, 32) == 31);
    CHECK(pm_page_address(PM_PAGE_CLASSIC, "not a server", "", "", out, sizeof out) == -1);
}

int main(void) {
    test_watch();
    test_evlog();
    test_screen();
    test_system_cursors();
    test_text();
    test_pointer();
    test_shape_pictures();
    test_lookup();
    test_keys();
    test_timers();
    test_store();
    test_server_text();
    test_connection();
    test_characters();
    test_open_url();
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("ok\n");
    return 0;
}
