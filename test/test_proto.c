/* Tests of the core's protocol reader (pn_proto.c), with a platform that records what is sent. */
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/pn_proto.h"

static int fails, open_now = 1;
static char sent[16][160];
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
    feed("PARLORNET/1\ttest\tAUTH=none\r\n");
    CHECK(pn_proto_greeting() && strcmp(pn_proto_greeting(), "PARLORNET/1\ttest\tAUTH=none") == 0);

    /* a reply with lines, split anywhere, with each line ending */
    CHECK(pn_req("LIST", keep, 0) == 0);
    CHECK(nsent == 1 && strcmp(sent[0], "LIST") == 0);
    feed("TABLE\t1\trev"); feed("ersi/1\r"); feed("\nTABLE\t2\tx\n\rTABLE\t3\ty\rOK\n");
    CHECK(calls == 1 && got_n == 3 && strcmp(got_lines[0], "TABLE\t1\treversi/1") == 0);
    CHECK(strcmp(got_lines[2], "TABLE\t3\ty") == 0 && strcmp(got_final, "OK") == 0);

    /* replies come in order */
    pn_req("A", keep, 0); pn_req("B", keep, 0);
    CHECK(pn_proto_waiting() == 2);
    feed("ERROR\tNOTURN\tit is not your turn\r\n");
    CHECK(calls == 2 && strcmp(got_final, "ERROR\tNOTURN\tit is not your turn") == 0);
    pn_err_text(got_final, buf, sizeof buf);
    CHECK(strcmp(buf, "It is not your turn") == 0);
    CHECK(pn_err_is(got_final, "NOTURN") && !pn_err_is(got_final, "NOTUR") && !pn_err_is("OK", "OK"));
    pn_err_text("ERROR\tLIMIT\twait=5 too many requests", buf, sizeof buf);
    CHECK(strcmp(buf, "Too many requests") == 0);
    pn_err_text("ERROR\tNOPLAYER", buf, sizeof buf);
    CHECK(strcmp(buf, "NOPLAYER") == 0);
    feed("ASK\tpassword\tPassword from the email\tsecret\tcred\r\n");
    CHECK(calls == 3 && pn_is(got_final, "ASK") && !pn_is(got_final, "AS"));

    /* a reply ends only at a line whose first field is OK, ERROR, ASK or MORE; a field that merely starts with
     * one of them is a data line, and so is a name with spaces */
    calls = 0;
    pn_req("WHO", keep, 0);
    feed("PLAYER\tOKAY\nPLAYER\tann smith\tidle=3\nERRORS\nOK\t2\n");
    CHECK(calls == 1 && got_n == 3 && strcmp(got_final, "OK\t2") == 0);
    pn_req("LIST", keep, 0);
    feed("TABLE\t1\nMORE\t5\n");
    CHECK(calls == 2 && got_n == 1 && strcmp(got_final, "MORE\t5") == 0);
    {
        pn_reply r;
        r.n = 0; r.lines = 0; r.final = got_final;
        CHECK(pn_ok(&r));
        r.final = "ERROR\tSYNTAX\tx";
        CHECK(!pn_ok(&r));
    }

    /* fields */
    CHECK(pn_field("EVENT\t4\t9\tCHAT\t1\thi there", 5, buf, sizeof buf) == 1 && strcmp(buf, "hi there") == 0);
    CHECK(pn_field("OK", 1, buf, sizeof buf) == 0 && buf[0] == 0);
    CHECK(pn_field("OK\t", 1, buf, sizeof buf) == 1 && buf[0] == 0);

    /* typed text: a TAB is four spaces, curly quotes are plain, other characters are dropped */
    pn_clean("a\tb \xE2\x80\x9Chi\xE2\x80\x9D it\xE2\x80\x99s caf\xC3\xA9\x01", buf, sizeof buf);
    CHECK(strcmp(buf, "a    b \"hi\" it's caf") == 0);

    /* a request line keeps its TABs and is cleaned to printable ASCII */
    nsent = 0;
    pn_req("CHAT\t1\t\xE2\x80\x9Chi\xE2\x80\x9D it\xE2\x80\x99s caf\xC3\xA9", 0, 0);
    CHECK(strcmp(sent[0], "CHAT\t1\t\"hi\" it's caf") == 0);

    /* a line of up to 127 characters is sent, and a longer one never is */
    {
        char longer[160];
        int i;
        for (i = 0; i < 127; i++) longer[i] = 'a';
        longer[127] = 0;
        nsent = 0; calls = 0;
        CHECK(pn_req(longer, keep, 0) == 0 && nsent == 1 && strlen(sent[0]) == 127);
        longer[127] = 'a'; longer[128] = 0;
        CHECK(pn_req(longer, keep, 0) == -1 && nsent == 1 && calls == 1 && pn_err_is(got_final, "TOOLONG"));
    }

    /* closing answers what waits */
    calls = 0;
    pn_proto_reset();
    feed("PARLORNET/1\ttest\r\n");
    pn_req("X", keep, 0);
    pn_proto_closed();
    CHECK(calls == 1 && pn_err_is(got_final, "CLOSED"));
    open_now = 0;
    calls = 0;
    CHECK(pn_req("X", keep, 0) == -1 && calls == 1);

    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("test_proto: ok\n");
    return 0;
}
