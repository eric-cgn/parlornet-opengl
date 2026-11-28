/* Tests of the core's protocol reader (pn_proto.c), with a platform that records what is sent. */
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/pn_proto.h"

static int fails, open_now = 1;
static char sent[16][96];
static int nsent;

void pf_conn_open(void) {}
void pf_conn_close(void) {}
int pf_conn_open_now(void) { return open_now; }
void pf_conn_send(const char *line) { if (nsent < 16) strcpy(sent[nsent++], line); }

#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char got_final[96], got_lines[8][96];
static int got_n, calls;
static void keep(void *ctx, const pn_reply *r) {
    int i;
    (void)ctx;
    calls++;
    strcpy(got_final, r->final);
    got_n = r->n;
    for (i = 0; i < r->n && i < 8; i++) strcpy(got_lines[i], r->lines[i]);
}

static void feed(const char *s) { pn_proto_feed(s, (int)strlen(s)); }

int main(void) {
    char buf[96];
    pn_proto_reset();
    feed("PARLORNET/1 test AUTH=none\r\n");
    CHECK(pn_proto_greeting() && strcmp(pn_proto_greeting(), "PARLORNET/1 test AUTH=none") == 0);

    /* a reply with lines, split anywhere, with each line ending */
    CHECK(pn_req("LST", keep, 0) == 0);
    CHECK(nsent == 1 && strcmp(sent[0], "LST") == 0);
    feed("TAB 1 rev"); feed("ersi/1\r"); feed("\nTAB 2 x\n\rTAB 3 y\rOK\n");
    CHECK(calls == 1 && got_n == 3 && strcmp(got_lines[0], "TAB 1 reversi/1") == 0);
    CHECK(strcmp(got_lines[2], "TAB 3 y") == 0 && strcmp(got_final, "OK") == 0);

    /* replies come in order */
    pn_req("A", keep, 0); pn_req("B", keep, 0);
    CHECK(pn_proto_waiting() == 2);
    feed("ERR NOTURN it is not your turn\r\n");
    CHECK(calls == 2 && strcmp(got_final, "ERR NOTURN it is not your turn") == 0);
    pn_err_text(got_final, buf, sizeof buf);
    CHECK(strcmp(buf, "It is not your turn") == 0);
    pn_err_text("ERR LIMIT wait=5 too many requests", buf, sizeof buf);
    CHECK(strcmp(buf, "Too many requests") == 0);
    pn_err_text("ERR NOPLAYER", buf, sizeof buf);
    CHECK(strcmp(buf, "NOPLAYER") == 0);
    feed("ASK pass Password secret cred\r\n");
    CHECK(calls == 3 && pn_starts(got_final, "ASK pass"));

    /* the line is cleaned and cut to 78 characters */
    nsent = 0;
    pn_req("CHT 1 \xE2\x80\x9Chi\xE2\x80\x9D it\xE2\x80\x99s caf\xC3\xA9 0123456789012345678901234567890123456789012345678901234567890123456789", 0, 0);
    CHECK(strlen(sent[0]) == 78 && strncmp(sent[0], "CHT 1 \"hi\" it's caf 0", 21) == 0);

    /* closing answers what waits */
    calls = 0;
    pn_req("X", keep, 0);
    pn_proto_closed();
    CHECK(calls == 1 && pn_starts(got_final, "ERR CLOSED"));
    open_now = 0;
    calls = 0;
    CHECK(pn_req("X", keep, 0) == -1 && calls == 1);

    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("test_proto: ok\n");
    return 0;
}
