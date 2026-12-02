/* ParlorNet Play's core: a game at a table. The table (table.c) does everything all games share: the players, the
 * clock, the table talk, polling for events and views, and the layout around the board. Each game draws its board
 * and turns the pointer and the keys into moves, through the functions below. A game keeps its state in its own
 * file; one table is open at a time.
 *
 * The board fills the screen. A game's actions are buttons the table lays over the board's corners or in a column
 * beside it on a wide screen and in a strip under it on a tall one, with a line of text over them. The usual next
 * step is primary. A step that ends the turn is never taken by Enter or the space bar while the turn is unfinished, and after a move the
 * keyboard's focus goes back to the board, never to such a button. */
#ifndef PN_GAME_H
#define PN_GAME_H

#include "gfx.h"
#include "pn_proto.h"

/* a scene for the board: the view, the items and the background; the table gives the room for the items */
typedef struct {
    gx_view view;
    gx_item *items;
    int n, max;
    unsigned bg;
    int top_room;               /* 1: the board has something at its top edge, so the line about the move goes above it */
    int fill;                   /* 1: the board lays itself out for the room it is given, whatever its shape (Rummy Tile) */
} g_scene;
/* a new item at the end of the scene, zeroed (or a spare one when the scene is full) */
gx_item *g_item(g_scene *sc, int type);

/* an action around the board */
#define GA_PLAIN 0
#define GA_PRIMARY 1
#define GA_DANGER 2
#define GA_ON 3                 /* a choice that is chosen */
#define GA_SLIDER 4             /* a slider: value from min to max */
#define GA_SMALL 5              /* a quiet, small button, for what is rarely wanted */
#define GA_ACTIONS 16
typedef struct {
    int id, kind, enabled;
    char label[40];
    int *value, min, max;       /* a slider's */
} g_action;
/* adds one to the list; returns it */
g_action *g_act(g_action *list, int *n, int id, const char *label, int kind, int enabled);

typedef struct {
    const char *key, *name;
    void (*open)(void);                         /* a new table: everything forgotten */
    void (*close)(void);
    void (*view)(int n, const char **lines);    /* a board: the lines of a BOARD body (the static data lines of RULES come first when they are new) */
    void (*event)(const char *text, int quiet); /* an event: its kind and fields joined by TAB; quiet: the history */
    int (*describe)(const char *text, char *out, int size);    /* the event in words; 0 when the game has none */
    void (*frame)(double now, g_scene *sc);
    int (*animating)(double now);
    void (*pointer)(int kind, float x, float y, int id, int touch, int mods);  /* in points on the surface */
    int (*keydown)(int key, int mods);          /* a key while the board has the focus; 1 when used */
    void (*status)(char *out, int size);        /* the state in words, for the board's label and screen readers */
    void (*hint)(char *out, int size);          /* a short word on your turn, over the board ("Roll the dice") */
    int (*actions)(g_action *out, char *line, int size);    /* the buttons around the board, and a line over them */
    void (*act)(int id);                        /* one of them pressed, or a slider moved */
    unsigned (*seat_color)(int seat);           /* the seat's color for the players' list; 0 for none */
    void (*overlay)(float x, float y, float w, float h);    /* widgets of its own over the board, or 0 */
    void (*palette)(void);                      /* the account's colors or settings changed */
    /* the scroll wheel over the board, in points on the surface; 1 when used (Rummy Tile zooms and pans with it) */
    int (*wheel)(float x, float y, float dx, float dy, int mods);
    /* how long the table waits after it plays this event before it plays the next, in ms, given how many events are
     * waiting behind it, so that a long backlog is played faster or not at all; 0 for none. A game with no such
     * function has every event played as it comes. */
    int (*event_ms)(const char *text, int backlog);
    /* a timer the game asked for with tb_wake went off */
    void (*tick)(void);
    /* a press of the pointer or a key anywhere on the screen, before it is handled */
    void (*input)(void);
} game_def;

/* ---- what the table offers a game ---------------------------------------------------------------------------- */
typedef struct {
    char status[96];            /* S, in the table's own words */
    int score[8], has_score[8];
    int clock_seat, clock_left; /* CLK: the seat whose clock runs and the seconds it had */
    double clock_at;
    int bot[8];
    int turn;                   /* W: the seat to move, or -1 */
} tb_common;

const char *tb_tid(void);
const char *tb_key(void);       /* the game's type, "reversi/1" */
int tb_seat(void);              /* this player's seat, or -1 for a watcher */
int tb_seats(void);
const char *tb_name(int seat);  /* the seat's player, or "seat 2" */
int tb_my_turn(void);
int tb_over(void);
int tb_started(void);           /* the game is under way (not waiting for players) */
const tb_common *tb_common_of(void);
const char *tb_chat_note(void); /* the private message shown in the chat window, for the tests */
int tb_events_waiting(void);    /* events of the table waiting to be played back, for the tests */
int bg_event_ms(const char *text, int backlog);
/* a move: MOVE table, then each token as a field of its own (the tokens are given with spaces between them). The
 * reply's events and the board after them are taken, and done (which may be 0) gets the final line as "OK", "OK more",
 * "OK done" or "ERROR". A refusal is shown as a note. */
typedef void (*tb_done_fn)(const char *final);
void tb_mov(const char *tokens, tb_done_fn done);
/* CHECK table tokens: what a move would do, without making it. The reply's OK has the answer as its second field. */
void tb_chk(const char *tokens, pn_reply_fn fn, void *ctx);
void tb_und(void);
void tb_end(void);
void tb_say(const char *text);      /* for screen readers */
void tb_toast(const char *text, int good);
void tb_sound(int which);
int tb_motion(void);
void tb_redraw(void);
int tb_board_focused(void);
int tb_bg_left(void);
/* the point on the board under (px, py), at height z */
void tb_at(float px, float py, float z, float *bx, float *by);
void tb_cursor(int shape);
/* asks for tick, in ms; another request replaces it */
void tb_wake(int ms);
/* whether the player has the automatic roll and end of turn on (Settings) */
int tb_auto_turn(void);
void tb_ask_letter(void (*fn)(char letter));
/* small things kept on this machine for each table, such as the places of a table's sets */
int tb_store_get(const char *what, char *out, int size);
void tb_store_set(const char *what, const char *value);
void tb_store_recent(const char *what, int keep);   /* after a tb_store_set: keeps the values of the last keep tables (at most 12) and deletes the rest */

/* the games */
/* Backgammon: the number on the last checker drawn of a point or of the bar that holds more than it draws, or 0 */
int bg_stack_number(int n, int on_bar);
/* where a game's movable things are on the surface, in points, one per line, for the tests of the pointer */
int rv_spots(char *out, int size);
int gw_spots(char *out, int size);
int rt_spots(char *out, int size);
int bg_spots(char *out, int size);
extern const game_def g_reversi, g_backgammon, g_gridwords, g_cannonfire, g_rummytile;
const game_def *game_for(const char *key);      /* the game's own board, or 0 */

#endif
