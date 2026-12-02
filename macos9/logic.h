/* The parts of the Mac OS 9 platform that need no Toolbox, so the tests can build and run them on any machine:
 * the keys, the timers, the preferences, the connection's line handling and the character set. */
#ifndef PM_LOGIC_H
#define PM_LOGIC_H

/* ---- keys ----------------------------------------------------------------------------------------------------- */
/* The modifier bits of a classic Mac event record. */
#define PM_CMD 0x0100
#define PM_SHIFT 0x0200
#define PM_LOCK 0x0400
#define PM_OPTION 0x0800
#define PM_CONTROL 0x1000

/* Turns a key event into the core's key code and its modifiers (PN_SHIFT and the others). ch is the character the
 * keyboard made, vk the key's virtual code, mods the event's modifiers. It returns 0 for a key the core does not
 * take, such as a letter typed with the Option key. */
int pm_key(int ch, int vk, int mods, int *pn_mods);

/* ---- the pointer ---------------------------------------------------------------------------------------------- */
/* A shape (PF_CUR_DEFAULT and the others) as runs along a row of its picture: from x for w pixels on row y, black or
 * white. The pointer's hot spot is at (hot_x, hot_y) in the picture. Returns how many runs it wrote, at most max. */
typedef struct { short x, y, w; unsigned char white; } pm_run;
#define PM_SHAPE_RUNS 96
int pm_shape_runs(int shape, pm_run *out, int max, int *hot_x, int *hot_y);
/* 1 when the program draws the pointer itself and hides the system's */
int pm_own_pointer(int in_front, int window_active, int inside);
/* The shape as a classic 16 by 16 cursor: 16 rows of data (black) and of mask (black and white), the leftmost pixel in
 * the high bit, and the hot spot. 0 when the shape does not fit in 16 by 16. */
int pm_shape_cursor(int shape, unsigned short data[16], unsigned short mask[16], int *hot_x, int *hot_y);
/* The Appearance Manager's theme cursor for a shape (kThemeArrowCursor and the others), and the classic cursor resource
 * that can stand in for it (iBeamCursor 1, crossCursor 2), or 0 for the arrow and -1 for none. */
long pm_theme_cursor(int shape);
int pm_classic_cursor(int shape);

/* ---- the window's place, and what the driver watches ----------------------------------------------------------- */
/* The window as the driver sees it: the front window, the window's place on the screen and size, and the size in bytes
 * and the bounding box of its visible region. */
typedef struct {
    long front;
    short left, top, width, height;
    short vis_size, vis_top, vis_left, vis_bottom, vis_right;
} pm_view;
int pm_view_same(const pm_view *a, const pm_view *b);        /* 1 when the context need not be told that the window changed */

#define PM_WATCH_FRONT 1
#define PM_WATCH_MENU 2
#define PM_WATCH_REGION 4
#define PM_WATCH_IN_UPDATE 1             /* a flag of a look: the program was between BeginUpdate and EndUpdate */
#define PM_WATCH_MS 30                   /* the driver looks every 30 ms */
#define PM_WATCH_SHOWN_MS 50             /* and shows the window's own pixels when a difference lasts 50 ms */
#define PM_WATCH_RUNS 32
/* A run of looks that differed from the last swap: its first and last look in ticks, how many looks, what differed, the
 * PM_WATCH_IN_UPDATE flag, the front window and the visible region at its first look, the front window at the swap, and the
 * name of the program that was running at its first look. */
typedef struct {
    long start, end, looks, front, base_front;
    int bits, flags;
    short vis_size, vis_top, vis_left, vis_bottom, vis_right;
    char app[20];
} pm_watch_run;
typedef struct {
    pm_view base;
    volatile int have;
    long samples, any, front, menu, region, runs, shown, longest, last_tick;
    int in;
    pm_watch_run cur;
    pm_watch_run done[PM_WATCH_RUNS];
    volatile long done_n;                /* the runs that ended, written at interrupt time */
    long read_n;                         /* the runs that the program has taken with pm_watch_next */
} pm_watch;
void pm_watch_baseline(pm_watch *w, const pm_view *v);       /* what a swap leaves as the thing to compare with */
/* One look, at tick: the PM_WATCH_ bits that differ. app is the running program's name as a Pascal string, or 0. */
int pm_watch_look(pm_watch *w, const pm_view *v, int menu_down, long tick, int flags, const unsigned char *app);
int pm_watch_next(pm_watch *w, pm_watch_run *out);           /* the oldest run not yet taken; 0 when there is none */
void pm_watch_run_text(const pm_watch_run *r, char *out, int size);
void pm_watch_text(const pm_watch *w, long now, char *out, int size);

/* ---- the ring of events and calls ------------------------------------------------------------------------------ */
void pm_evlog_clear(void);
void pm_evlog_null(void);                                    /* a null event, which is only counted */
void pm_evlog_add(long tick, const char *kind, const char *text);
void pm_evlog_repeat(long tick, const char *kind, const char *text);   /* one more of the last line, when it is of this kind */
long pm_evlog_count(void);                                   /* how many are kept, at most 300 */
long pm_evlog_updates_within(long now, long window);         /* update events in the last window ticks */
long pm_evlog_since_update(long now);                        /* ticks since the last update event, or -1 */
long pm_evlog_text(char *out, long max);                     /* the kept lines as plain text, oldest first, with CR line ends */

/* ---- the screen's color depth (screen.c) ---------------------------------------------------------------------- */
const char *pm_screen_name(int bits);                        /* "256 colors", "thousands of colors" */
int pm_screen_plan(int bits, int has16, int has32);          /* 0 keep it, 16 or 32 change to it, -1 it cannot be used */
int pm_format_ok(long red, long green, long blue);           /* 1 when each color has at least 5 bits */
void pm_screen_text(int bits, int was, char *out, int size); /* was: the depth before the program changed it, or 0 */
/* How the OpenGL driver shows the program's frames. The PowerBook Air's plug-in answers aglGetInteger with 'PBAp': 1
 * when it puts the frames on the screen itself (the direct copy, which cuts a box out of the picture around the system's
 * pointer), 0 when it copies them into the window (the window copy, as a real card does). An older plug-in says the
 * call worked and leaves the value as it was, and any other renderer says it failed: that renderer draws into the
 * window, as a real card does. call_ok is what aglGetInteger returned and value what it left in params[0], which the
 * program sets to -1 first. */
#define PM_AGL_PRESENT 0x50424170L
enum { PM_PRESENT_UNKNOWN = -1, PM_PRESENT_WINDOW = 0, PM_PRESENT_DIRECT = 1 };
int pm_present_mode(int call_ok, long value);
const char *pm_present_name(int mode);
#define PM_NEEDS_COLORS "ParlorNet Play needs thousands of colors. Open the Monitors control panel, choose Thousands, and start Play again."

/* ---- timers --------------------------------------------------------------------------------------------------- */
#define PM_TIMERS 128
void pm_timer_set(int id, double due_ms);           /* due_ms is a time on the platform's clock */
int pm_timer_pop(double now_ms);                    /* the id of a timer that is due, which it clears, or -1 */
double pm_timer_wait(double now_ms);                /* milliseconds to the next timer, or -1 when there is none */

/* ---- preferences ---------------------------------------------------------------------------------------------- */
void pm_store_clear(void);
int pm_store_get(const char *key, char *out, int size);     /* the value's length, or -1 */
int pm_store_set(const char *key, const char *value);       /* 1 when something changed; value 0 removes the key */
long pm_store_encode(char *out, long max);                  /* the text of the preferences file, its length, or -1 when it does not fit */
void pm_store_decode(const char *data, long n);

/* ---- the connection ------------------------------------------------------------------------------------------- */
/* The line handling of the connection to a parlor's native port, apart from the network under it. */
#define PM_PORT 6501
#define PM_DEFAULT_SERVER "parlornet.org"      /* where a first launch connects, until the player chooses another address */
int pm_parse_server(const char *text, char *host, int hsize, int *port);   /* "host" or "host:port"; 1 when it is one */

typedef struct pm_transport {
    int (*open)(const char *host, int port);        /* starts connecting; 0, or an error */
    int (*state)(void);                              /* PM_NET_CONNECTING, PM_NET_UP or PM_NET_DOWN */
    long (*send)(const char *bytes, long n);         /* bytes taken (0 when full), or -1 on an error */
    long (*recv)(char *bytes, long max);             /* bytes read, 0 for none, or -1 when the connection closed */
    void (*close)(void);
} pm_transport;
#define PM_NET_CONNECTING 0
#define PM_NET_UP 1
#define PM_NET_DOWN 2
#define PM_NET_RESOLVING 3          /* the name of the server is being looked up */
#define PM_NET_NAME_FAILED 4        /* the name was not found */

/* What the connection tells the core. In the program these are pn_conn_up and the others. */
typedef struct pm_conn_events {
    void (*up)(void);
    void (*bytes)(const char *bytes, int n);
    void (*down)(void);
    void (*note)(const char *text);                  /* what the program is doing, in words, while it connects or after it failed */
} pm_conn_events;

void pm_conn_init(const pm_transport *t, const pm_conn_events *ev);
void pm_conn_set_server(const char *text);          /* the address to connect to, as typed */
int pm_conn_has_server(void);
void pm_conn_open(void);
void pm_conn_send(const char *line);
void pm_conn_close(void);
int pm_conn_is_up(void);
void pm_conn_idle(double now_ms);                   /* called often: finishes connecting, sends what is queued, reads */
const char *pm_conn_error(void);                    /* why the last connection failed, in words, or "" */

/* ---- characters ----------------------------------------------------------------------------------------------- */
/* The Mac Roman code of a Unicode character, or -1 when Mac Roman has none. */
int pm_macroman(unsigned code);
/* The advance, in 64ths of the size, of a character that Mac Roman lacks and the glyph code draws by hand, or 0. */
int pm_shape_advance(unsigned code);
/* UTF-8 text as the Mac Roman that QuickDraw's text and the Toolbox's dialogs are in. A character that Mac Roman lacks
 * becomes plain ASCII that stands for it, such as "x" for the multiplication sign, and a byte that is not valid UTF-8
 * becomes "?". The room is size bytes with the NUL; the length is returned. */
int pm_utf8_to_macroman(const char *in, char *out, int size);
/* The core's own text is not UTF-8. It is printable ASCII and a few single bytes of its own (core/text.h), and a
 * message that the platform gives the core is written the same way. */
#define PM_ELLIPSIS "\x80"              /* TX_ELLIPSIS */
/* Mac Roman to Unicode, for the text of an edit box. */
unsigned pm_unicode(unsigned char mac);

#endif
