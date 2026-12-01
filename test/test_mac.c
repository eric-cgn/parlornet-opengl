/* Tests of the Mac OS 9 platform's logic (macos9/): the keys, the timers, the preferences, the line handling of the
 * connection, and the character set. The network under the connection is a fake that records what is sent. */
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "../macos9/logic.h"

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
    CHECK(!strcmp(noted, "Looking up parlornet.org\xE2\x80\xA6") && ups == 0 && downs == 0 && !pm_conn_is_up());
    pm_conn_idle(15000);
    CHECK(downs == 0);
    /* the lookup ends and the connection starts: the time to connect counts from there */
    net_state = PM_NET_CONNECTING;
    pm_conn_idle(25000);
    CHECK(!strcmp(noted, "Connecting to parlornet.org\xE2\x80\xA6") && downs == 0);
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

/* what the driver watches: the front window, a menu, and the size and bounding box of the visible region */
static void test_watch(void) {
    pm_view a, b;
    pm_watch w;
    char text[200];
    memset(&a, 0, sizeof a);
    a.front = 1000; a.left = 77; a.top = 44; a.width = 1280; a.height = 830;
    a.vis_size = 10; a.vis_top = 44; a.vis_left = 77; a.vis_bottom = 874; a.vis_right = 1357;
    memset(&w, 0, sizeof w);
    CHECK(pm_watch_sample(&w, &a, 0) == 0 && w.samples == 0);          /* nothing before the first swap */
    pm_watch_baseline(&w, &a);
    CHECK(pm_watch_sample(&w, &a, 0) == 0 && w.samples == 1 && w.any == 0);
    b = a;
    b.front = 2000;
    CHECK(pm_watch_sample(&w, &b, 0) == PM_WATCH_FRONT);
    CHECK(pm_watch_sample(&w, &a, 1) == PM_WATCH_MENU);
    b = a;
    b.vis_size = 24;                                                  /* another window cut a notch out of the region */
    CHECK(pm_watch_sample(&w, &b, 0) == PM_WATCH_REGION);
    b = a;
    b.vis_bottom = 870;
    CHECK(pm_watch_sample(&w, &b, 0) == PM_WATCH_REGION);
    b = a;
    b.front = 2000; b.vis_left = 100;
    CHECK(pm_watch_sample(&w, &b, 1) == (PM_WATCH_FRONT | PM_WATCH_MENU | PM_WATCH_REGION));
    CHECK(w.samples == 6 && w.front == 2 && w.menu == 2 && w.region == 3 && w.any == 5);
    /* a swap takes what the window is then as the thing to compare with */
    pm_watch_baseline(&w, &b);
    CHECK(pm_watch_sample(&w, &b, 0) == 0);
    pm_watch_text(&w, text, sizeof text);
    CHECK(strstr(text, "front 2") && strstr(text, "menu 2") && strstr(text, "region 3 of 7 looks"));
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
        /* the arrow's tip is its hot spot: one black pixel in the top left corner, and nothing is above or left of it */
        pm_run runs[PM_SHAPE_RUNS];
        int hx, hy, n = pm_shape_runs(PF_CUR_DEFAULT, runs, PM_SHAPE_RUNS, &hx, &hy), i;
        CHECK(hx == 0 && hy == 0 && runs[0].x == 0 && runs[0].y == 0 && runs[0].w == 1 && !runs[0].white);
        for (i = 0; i < n; i++) CHECK(runs[i].x >= 0 && runs[i].y >= 0);
        /* the runs of a row do not overlap and a row's runs are in order */
        for (i = 1; i < n; i++) if (runs[i].y == runs[i - 1].y) CHECK(runs[i].x >= runs[i - 1].x + runs[i - 1].w);
    }
    {
        /* the pointer of the hand is the one that was drawn through QuickDraw before: its tip is at (5, 0) */
        pm_run runs[PM_SHAPE_RUNS];
        int hx, hy;
        pm_shape_runs(PF_CUR_POINTER, runs, PM_SHAPE_RUNS, &hx, &hy);
        CHECK(hx == 5 && hy == 0);
        pm_shape_runs(PF_CUR_AIM, runs, PM_SHAPE_RUNS, &hx, &hy);
        CHECK(hx == 7 && hy == 7);
    }
    /* the program's own pointer shows only over the window's contents, with the program in front and the window active */
    CHECK(pm_own_pointer(1, 1, 1) == 1);
    CHECK(pm_own_pointer(0, 1, 1) == 0);          /* the program is in the background */
    CHECK(pm_own_pointer(1, 0, 1) == 0);          /* the window is not the active one: a dialog or another window is in front */
    CHECK(pm_own_pointer(1, 1, 0) == 0);          /* over the menu bar, the title bar or beyond the window */
}

int main(void) {
    test_watch();
    test_pointer();
    test_lookup();
    test_keys();
    test_timers();
    test_store();
    test_server_text();
    test_connection();
    test_characters();
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("ok\n");
    return 0;
}
