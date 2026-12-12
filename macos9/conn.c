/* Mac OS 9 platform: the line handling of the connection to a parlor's native port, apart from the network under it.
 * The program first sends the opening line PARLORNET/1 with the line ending it chooses, CR LF, and ends every line it
 * sends with the same ending (docs/protocol.md in the server's repository). Everything it reads goes to the core
 * as it comes, since the core cuts the lines. See logic.h. */
#include <string.h>
#include "logic.h"

#define OUTMAX 16384
#define CONNECT_MS 30000.0
#define LOOKUP_MS 20000.0
#define READ_MAX 65536L

enum { IDLE, CONNECTING, UP, CLOSING };

static const pm_transport *net;
static pm_conn_events ev;
static int state = IDLE;
static char server[300];
static char host[260];
static int port = PM_PORT;
static char out[OUTMAX];
static long out_head, out_tail;
static double started;
static int looking;
static char error[100];

/* what the program is doing, said in the connect screen: the sentence made of a start, the server's name and an end */
static void note_about(const char *start, const char *end) {
    char text[300];
    size_t n = 0, k;
    for (k = 0; start[k] && n < sizeof text - 1; k++) text[n++] = start[k];
    for (k = 0; host[k] && n < sizeof text - 1; k++) text[n++] = host[k];
    for (k = 0; end[k] && n < sizeof text - 1; k++) text[n++] = end[k];
    text[n] = 0;
    if (ev.note) ev.note(text);
}

static void say(const char *text) {
    size_t n = strlen(text);
    if (n > sizeof error - 1) n = sizeof error - 1;
    memcpy(error, text, n);
    error[n] = 0;
}

void pm_conn_init(const pm_transport *t, const pm_conn_events *e) {
    net = t;
    ev = *e;
    state = IDLE;
    looking = 0;
    server[0] = 0;
    error[0] = 0;
}

int pm_parse_server(const char *text, char *h, int hsize, int *p) {
    int n = 0, colon = -1, i;
    long num = 0;
    char buf[300];
    while (*text == ' ') text++;
    while (text[n] && n < (int)sizeof buf - 1) { buf[n] = text[n]; n++; }
    while (n > 0 && buf[n - 1] == ' ') n--;
    buf[n] = 0;
    if (!n) return 0;
    for (i = 0; i < n; i++) {
        char c = buf[i];
        if (c == ':') { if (colon >= 0) return 0; colon = i; continue; }
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_')) return 0;
    }
    if (colon == 0 || colon == n - 1) return 0;
    if (colon > 0) {
        for (i = colon + 1; i < n; i++) {
            if (buf[i] < '0' || buf[i] > '9') return 0;
            num = num * 10 + (buf[i] - '0');
            if (num > 65535) return 0;
        }
        if (num < 1) return 0;
        n = colon;
    } else num = PM_PORT;
    if (n >= hsize || n > 255) return 0;
    memcpy(h, buf, (size_t)n);
    h[n] = 0;
    *p = (int)num;
    return 1;
}

void pm_conn_set_server(const char *text) {
    size_t n = strlen(text);
    if (n > sizeof server - 1) n = sizeof server - 1;
    memcpy(server, text, n);
    server[n] = 0;
}

int pm_conn_has_server(void) { return pm_parse_server(server, host, sizeof host, &port); }

static void queue(const char *bytes, long n) {
    long used = out_tail - out_head;
    if (used + n > OUTMAX) {
        say("The connection is too slow for what Play has to send.");
        state = CLOSING;
        return;
    }
    if (out_tail + n > OUTMAX) {
        memmove(out, out + out_head, (size_t)used);
        out_head = 0;
        out_tail = used;
    }
    memcpy(out + out_tail, bytes, (size_t)n);
    out_tail += n;
}

void pm_conn_open(void) {
    int err;
    out_head = out_tail = 0;
    error[0] = 0;
    if (state != IDLE) return;
    looking = 0;
    if (!pm_parse_server(server, host, sizeof host, &port)) {
        say("There is no server address.");
        state = CLOSING;
        return;
    }
    err = net->open(host, port);
    if (err) {
        say("The connection could not be started.");
        state = CLOSING;
        return;
    }
    state = CONNECTING;
    started = -1;
}

void pm_conn_send(const char *line) {
    if (state != UP) return;
    queue(line, (long)strlen(line));
    queue("\r\n", 2);
}

void pm_conn_close(void) {
    state = CLOSING;
}

int pm_conn_is_up(void) { return state == UP; }

const char *pm_conn_error(void) { return error; }

static void finish(void) {
    net->close();
    state = IDLE;
    looking = 0;
    out_head = out_tail = 0;
    ev.down();
    if (error[0] && ev.note) ev.note(error);        /* the core's own words say only that the server is not answering */
}

/* the name of the server was not found, or the resolver did not answer in time */
static void lookup_failed(void) {
    char text[300];
    size_t n = 0, k;
    const char *a = "Cannot find ", *b = ". Check the network connection.";
    for (k = 0; a[k]; k++) text[n++] = a[k];
    for (k = 0; host[k] && n < 250; k++) text[n++] = host[k];
    for (k = 0; b[k]; k++) text[n++] = b[k];
    text[n] = 0;
    say(text);
    finish();
}

void pm_conn_idle(double now_ms) {
    char buf[1024];
    long total = 0;
    if (state == CONNECTING) {
        int s = net->state();
        if (started < 0) started = now_ms;
        if (s == PM_NET_RESOLVING) {
            if (!looking) { looking = 1; note_about("Looking up ", PM_ELLIPSIS); }
            if (now_ms - started > LOOKUP_MS) lookup_failed();
            return;
        }
        if (looking) {
            looking = 0;
            started = now_ms;               /* the time to connect counts from the end of the lookup */
            if (s != PM_NET_NAME_FAILED) note_about("Connecting to ", PM_ELLIPSIS);
        }
        if (s == PM_NET_NAME_FAILED) {
            lookup_failed();
            return;
        }
        if (s == PM_NET_UP) {
            state = UP;
            queue("PARLORNET/1\r\n", 13);
            ev.up();
        } else if (s == PM_NET_DOWN) {
            say("The server did not accept the connection.");
            finish();
            return;
        } else if (now_ms - started > CONNECT_MS) {
            say("The server did not answer.");
            finish();
            return;
        }
    }
    if (state == UP) {
        while (out_head < out_tail) {
            long n = net->send(out + out_head, out_tail - out_head);
            if (n < 0) { say("The connection was lost while sending."); state = CLOSING; break; }
            if (n == 0) break;
            out_head += n;
        }
        if (out_head == out_tail) out_head = out_tail = 0;
    }
    while (state == UP && total < READ_MAX) {
        long n = net->recv(buf, (long)sizeof buf);
        if (n == 0) break;
        if (n < 0) { say("The server closed the connection."); state = CLOSING; break; }
        total += n;
        ev.bytes(buf, (int)n);
    }
    if (state == CLOSING) finish();
}
