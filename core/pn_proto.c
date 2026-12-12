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

int pn_is(const char *line, const char *word) {
    while (*word) if (*line++ != *word++) return 0;
    return *line == 0 || *line == '\t';
}

int pn_ok(const pn_reply *r) { return pn_is(r->final, "OK") || pn_is(r->final, "MORE"); }

int pn_field(const char *line, int i, char *out, int size) {
    const char *p = line;
    int o = 0;
    out[0] = 0;
    while (i > 0) {
        while (*p && *p != '\t') p++;
        if (!*p) return 0;
        p++; i--;
    }
    while (*p && *p != '\t' && o < size - 1) out[o++] = *p++;
    out[o] = 0;
    return 1;
}

static int final_line(const char *s) { return pn_is(s, "OK") || pn_is(s, "ERROR") || pn_is(s, "ASK") || pn_is(s, "MORE"); }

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
    while (qn) { drop_lines(); deliver("ERROR\tCLOSED\tThe connection closed."); }
    have_greeting = 0;
}

const char *pn_proto_greeting(void) { return have_greeting ? greeting : 0; }

int pn_proto_waiting(void) { return qn; }

/* Printable ASCII only. A TAB is kept when it separates fields, and becomes four spaces in typed text. */
static void clean_to(const char *in, char *out, int size, int keep_tab) {
    int o = 0;
    const unsigned char *s = (const unsigned char *)in;
    while (*s && o < size - 1) {
        unsigned char c = *s++;
        if (c >= 0x20 && c < 0x7f) { out[o++] = (char)c; continue; }
        if (c == '\t') {
            if (keep_tab) out[o++] = '\t';
            else { int k; for (k = 0; k < 4 && o < size - 1; k++) out[o++] = ' '; }
            continue;
        }
        /* UTF-8 curly quotes (E2 80 98/99/9C/9D) become plain ones; other bytes outside ASCII are dropped */
        if (c == 0xE2 && s[0] == 0x80 && (s[1] == 0x98 || s[1] == 0x99)) { out[o++] = '\''; s += 2; continue; }
        if (c == 0xE2 && s[0] == 0x80 && (s[1] == 0x9C || s[1] == 0x9D)) { out[o++] = '"'; s += 2; continue; }
    }
    out[o] = 0;
}

void pn_clean(const char *in, char *out, int size) { clean_to(in, out, size, 0); }

static void refuse(pn_reply_fn fn, void *ctx, const char *final) {
    if (fn) { pn_reply r; r.n = 0; r.lines = 0; r.final = final; fn(ctx, &r); }
}

int pn_req(const char *line, pn_reply_fn fn, void *ctx) {
    char clean[PN_LINE_MAX + 2];
    clean_to(line, clean, sizeof clean, 1);
    if (strlen(clean) > PN_LINE_MAX) { refuse(fn, ctx, "ERROR\tTOOLONG\tThat is too long to send."); return -1; }
    if (!pf_conn_open_now() || qn == QMAX) { refuse(fn, ctx, "ERROR\tCLOSED\tYou are not connected."); return -1; }
    q[(qhead + qn) % QMAX].fn = fn;
    q[(qhead + qn) % QMAX].ctx = ctx;
    qn++;
    pf_conn_send(clean);
    return 0;
}

int pn_err_is(const char *final, const char *code) {
    char c[32];
    return pn_is(final, "ERROR") && pn_field(final, 1, c, sizeof c) && strcmp(c, code) == 0;
}

void pn_err_text(const char *final, char *out, int size) {
    char code[32], text[160];
    const char *s;
    int o = 0;
    pn_field(final, 1, code, sizeof code);
    pn_field(final, 2, text, sizeof text);
    s = text;
    /* the seconds to wait come first, as "wait=5 too many requests" */
    if (pn_starts(s, "wait=")) { while (*s && *s != ' ') s++; if (*s) s++; }
    if (!*s) {
        while (code[o] && o < size - 1) { out[o] = code[o]; o++; }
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
