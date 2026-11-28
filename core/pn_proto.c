/* ParlorNet Play's core: PARLORNET/1 over the platform's connection. See pn_proto.h. */
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "pn_proto.h"

#define QMAX 64                 /* requests that may wait at once */

typedef struct { pn_reply_fn fn; void *ctx; } waiter;

static char greeting[128];
static int have_greeting;
static char part[512];          /* a line coming in */
static int plen;
static int last_cr;             /* the byte before was a CR: an LF right after it ends nothing more */
static char **rlines;           /* the reply's lines so far */
static int rn, rcap;
static waiter q[QMAX];
static int qhead, qn;

static void drop_lines(void) {
    int i;
    for (i = 0; i < rn; i++) free(rlines[i]);
    rn = 0;
}

void pn_proto_reset(void) {
    drop_lines();
    have_greeting = 0; greeting[0] = 0; plen = 0; last_cr = 0; qhead = 0; qn = 0;
}

int pn_starts(const char *s, const char *prefix) {
    while (*prefix) if (*s++ != *prefix++) return 0;
    return 1;
}

int pn_ok(const pn_reply *r) { return pn_starts(r->final, "OK"); }

static int final_line(const char *s) { return pn_starts(s, "OK") || pn_starts(s, "ERR") || pn_starts(s, "ASK"); }

static void deliver(const char *final) {
    pn_reply r;
    waiter w = {0, 0};
    if (qn) { w = q[qhead]; qhead = (qhead + 1) % QMAX; qn--; }
    r.n = rn; r.lines = (const char **)rlines; r.final = final;
    if (w.fn) w.fn(w.ctx, &r);
    drop_lines();
}

static void line(const char *s) {
    if (!have_greeting) {
        strncpy(greeting, s, sizeof greeting - 1);
        greeting[sizeof greeting - 1] = 0;
        have_greeting = 1;
        return;
    }
    if (final_line(s)) { deliver(s); return; }
    if (rn == rcap) {
        int cap = rcap ? rcap * 2 : 32;
        char **nl = (char **)realloc(rlines, cap * sizeof *nl);
        if (!nl) return;
        rlines = nl; rcap = cap;
    }
    rlines[rn] = (char *)malloc(strlen(s) + 1);
    if (!rlines[rn]) return;
    strcpy(rlines[rn++], s);
}

void pn_proto_feed(const char *bytes, int n) {
    int i;
    for (i = 0; i < n; i++) {
        char c = bytes[i];
        if (c == '\r' || c == '\n') {
            /* CR LF and LF CR are one line ending; so is a lone CR or LF */
            if (plen == 0 && last_cr && last_cr != c) { last_cr = 0; continue; }
            part[plen] = 0;
            line(part);
            plen = 0;
            last_cr = c;
            continue;
        }
        last_cr = 0;
        if (plen < (int)sizeof part - 1) part[plen++] = c;
    }
}

void pn_proto_closed(void) {
    while (qn) { drop_lines(); deliver("ERR CLOSED the connection closed"); }
    have_greeting = 0;
}

const char *pn_proto_greeting(void) { return have_greeting ? greeting : 0; }

int pn_proto_waiting(void) { return qn; }

void pn_clean(const char *in, char *out, int size) {
    int o = 0;
    const unsigned char *s = (const unsigned char *)in;
    while (*s && o < size - 1) {
        unsigned char c = *s++;
        if (c >= 0x20 && c < 0x7f) { out[o++] = (char)c; continue; }
        /* UTF-8 curly quotes (E2 80 98/99/9C/9D) become plain ones; other bytes outside ASCII are dropped */
        if (c == 0xE2 && s[0] == 0x80 && (s[1] == 0x98 || s[1] == 0x99)) { out[o++] = '\''; s += 2; continue; }
        if (c == 0xE2 && s[0] == 0x80 && (s[1] == 0x9C || s[1] == 0x9D)) { out[o++] = '"'; s += 2; continue; }
    }
    out[o] = 0;
}

int pn_req(const char *line, pn_reply_fn fn, void *ctx) {
    char clean[PN_LINE_MAX + 1];
    pn_clean(line, clean, sizeof clean);
    if (!pf_conn_open_now() || qn == QMAX) {
        if (fn) { pn_reply r; r.n = 0; r.lines = 0; r.final = "ERR CLOSED not connected"; fn(ctx, &r); }
        return -1;
    }
    q[(qhead + qn) % QMAX].fn = fn;
    q[(qhead + qn) % QMAX].ctx = ctx;
    qn++;
    pf_conn_send(clean);
    return 0;
}

void pn_err_text(const char *final, char *out, int size) {
    const char *s = final;
    int sp = 0, o = 0;
    /* skip "ERR CODE " and a "wait=n " after it */
    while (*s && sp < 2) { if (*s == ' ') sp++; s++; }
    if (pn_starts(s, "wait=")) { while (*s && *s != ' ') s++; if (*s) s++; }
    if (!*s) {
        /* no words: the code itself */
        s = final;
        while (*s && *s != ' ') s++;
        if (*s) s++;
        while (*s && *s != ' ' && o < size - 1) out[o++] = *s++;
        out[o] = 0;
        if (!o && size > 5) strcpy(out, "Error");
        return;
    }
    while (*s && o < size - 1) {
        char c = *s++;
        if (o == 0 && c >= 'a' && c <= 'z') c = (char)(c - 32);
        out[o++] = c;
    }
    out[o] = 0;
}
