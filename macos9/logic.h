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
typedef struct { pm_view base; int have; long samples, front, menu, region, any; } pm_watch;
void pm_watch_baseline(pm_watch *w, const pm_view *v);       /* what a swap leaves as the thing to compare with */
int pm_watch_sample(pm_watch *w, const pm_view *v, int menu_down);   /* the PM_WATCH_ bits that differ, and counts them */
void pm_watch_text(const pm_watch *w, char *out, int size);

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
/* Mac Roman to Unicode, for the text of an edit box. */
unsigned pm_unicode(unsigned char mac);

#endif
