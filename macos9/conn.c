/* Mac OS 9 platform: the line handling of the connection to a parlor's native port, apart from the network under it.
 * The program first sends the opening line PARLORNET/1 with the line ending it chooses, CR LF, and ends every line it
 * sends with the same ending (docs/protocol.md in the server's repository). Everything it reads goes to the core
 * as it comes, since the core cuts the lines. See logic.h. */
#include <string.h>
#include "logic.h"

#define OUTMAX 16384
#define CONNECT_MS 30000.0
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
static char error[100];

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
        say("Too much waiting to be sent.");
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
    out_head = out_tail = 0;
    ev.down();
}

void pm_conn_idle(double now_ms) {
    char buf[1024];
    long total = 0;
    if (state == CONNECTING) {
        int s = net->state();
        if (started < 0) started = now_ms;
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
