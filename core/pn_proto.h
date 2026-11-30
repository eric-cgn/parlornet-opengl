/* ParlorNet Play's core: PARLORNET/1 (docs/protocol.md) over whatever message stream the platform gives.
 *
 * The platform hands every line it receives to pn_proto_feed(), and sends what pn_proto asks of it with
 * pf_conn_send(). Every line is fields separated by one TAB. The first line from the server is the greeting. After
 * it, each request gets one reply: any number of lines and then one final line whose first field is OK, ERROR, ASK
 * or MORE. Replies come in the order the requests went, so a queue of callbacks is enough. */
#ifndef PN_PROTO_H
#define PN_PROTO_H

#define PN_LINE_MAX 127         /* the longest request line, without its line ending */

/* A reply: its lines before the final one, and the final line. The strings belong to pn_proto and last only
 * for the call. */
typedef struct {
    int n;
    const char **lines;
    const char *final;
} pn_reply;

typedef void (*pn_reply_fn)(void *ctx, const pn_reply *r);
/* a request's context made from a number, such as a count that tells a screen's replies from those of a screen
 * that has closed since, and the number again */
#define GEN(g) ((void *)(size_t)(g))
#define UNGEN(p) ((int)(size_t)(p))

/* Starts a new connection's state: no greeting yet, nothing waiting. */
void pn_proto_reset(void);
/* Bytes from the connection. Lines end with LF, CR LF, LF CR or CR. */
void pn_proto_feed(const char *bytes, int n);
/* The connection closed: every request still waiting gets "ERROR CLOSED". */
void pn_proto_closed(void);
/* The server's greeting, or 0 before it came. */
const char *pn_proto_greeting(void);
/* Sends a request line. The line is fields joined by TAB and must hold only printable ASCII and TAB. A line of
 * more than PN_LINE_MAX characters is never sent, since the server closes the connection on one. fn (which may be
 * 0) gets the reply. Returns 0, or -1 when the connection is not open or the line is too long (fn then gets an
 * ERROR final line at once). */
int pn_req(const char *line, pn_reply_fn fn, void *ctx);
/* How many requests wait for their replies. */
int pn_proto_waiting(void);

/* Small helpers for reading replies. */
int pn_starts(const char *s, const char *prefix);
/* The reply ended in OK, or in MORE, which cuts a list: the rows before it are good. */
int pn_ok(const pn_reply *r);
/* The first field of a line is word. */
int pn_is(const char *line, const char *word);
/* Field i of a line (0 is the first), copied to out; 1 when the line has it, else out is empty and the result 0. */
int pn_field(const char *line, int i, char *out, int size);
/* The final line is an ERROR with this code. */
int pn_err_is(const char *final, const char *code);
/* The text of an ERROR line for a person: "ERROR NOTURN it is not your turn" -> "It is not your turn". The code
 * stands in for a missing text. */
void pn_err_text(const char *final, char *out, int size);
/* Cleans text a person typed to printable ASCII as the protocol needs: each TAB becomes four spaces, curly quotes
 * become plain ones and other characters are dropped. */
void pn_clean(const char *in, char *out, int size);

#endif
