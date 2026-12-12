/* ParlorNet Play's core: the program around the games. The connection and the session, the screens (sign-in, the
 * lobby, activity, the leaderboard and a table), the windows over them (the message of the day, a profile,
 * settings, a question), the address of each screen and what every screen shares: the bar at the top, the cards,
 * the colors and the sizes. */
#ifndef PN_APP_H
#define PN_APP_H

#include "pn_proto.h"
#include "ui.h"

#define SC_CONNECT 0
#define SC_SIGNIN 1
#define SC_LOBBY 2
#define SC_ACTIVITY 3
#define SC_SCORES 4
#define SC_TABLE 5

/* a game the server hosts, one GAME line: its type, a ruleset, its name and how many play */
#define APP_GAMES 48
typedef struct { char key[24], rules[24], name[40]; int min, max, staged, nomoves; } app_game;

typedef struct {
    int screen;
    int up;                     /* the connection is open and greeted */
    int lost;                   /* it closed: trying again */
    int retry;                  /* the server did not answer: a button to try again */
    char server[24];            /* the server's name, from the greeting */
    int auth_none, signup_email;
    int chat_mode;              /* what players may say: APP_CHAT_OPEN, APP_CHAT_PRESET or APP_CHAT_OFF */
    int nphr;                   /* in preset mode, the phrases (numbered from 1 by their place) */
    char phr[40][60];
    char cred_label[32];        /* what the server calls the password */
    char me[16];                /* the player signed in, or "" */
    app_game gam[APP_GAMES];
    int ngam;
    char motd[30000];        /* the message of the day: at most 73 characters to a line, and as many lines as the operator wants */
    char classic[160];          /* the classic pages' address, or "" */
    char terms[160];            /* the address of the site's terms and privacy page, or "" while it has none */
    /* this machine's settings */
    int sound, less_motion;
    int auto_turn;              /* Backgammon rolls and ends the turn after a countdown */
    int detail;                 /* graphics detail: GX_LOW or GX_HIGH (gx_set_detail) */
    int large;                  /* large textures, 1 or 0 (gx_set_large) */
    /* the account's */
    int bg_left;                /* Backgammon's home board on the left */
    char notify[24];            /* the kinds of notification, PREFS notify, or "" when not known */
    /* the server's clock: its time (seconds since 1970) when pf_now_ms() was at_ms */
    double srv_secs, srv_at;
    int narrow;                 /* a phone held upright or a narrow window */
    int hidden;                 /* the program is out of sight: polling waits */
    int stats;                  /* the debug line of what a frame costs is drawn (the web: ?stats in the address) */
} app_t;
#define APP_CHAT_OPEN 0
#define APP_CHAT_PRESET 1
#define APP_CHAT_OFF 2
/* what the last frame cost, as one line of text, for the budget in docs/platform.md and the debug line */
int pn_stats(char *out, int size);
/* the boxes of what the table shows, as lines for the tests of the layout: "layout corners|sides|strips", then "name x y w h"
 * for the board, the players, the line about the move, the way back and the tools, and "b|s|g x y w h label" for the widgets */
int pn_layout(char *out, int size);
int pn_spots(char *out, int size);      /* for the tests: where the movable things of the board are, as lines "name x y" in points */
extern app_t A;
/* asks the server for the chat mode and, in preset mode, the phrases (CHL): at a table, in case the server changed it */
void app_ask_chat(void);

/* a request whose reply nobody waits for */
void app_send(const char *line);
/* the server's text in plain words: the names of requests it may use, END and UND, become Done and Undo */
void app_plain(char *s, int size);
const char *app_game_name(const char *key);
const app_game *app_game_of(const char *key);
/* the game of a table the program has listed or opened ("reversi/1"), or "" */
const char *app_game_of_table(const char *id);
void app_remember_game(const char *id, const char *key);
/* moves to a screen by its address: "#/lobby", "#/table/12", "#/activity", "#/scores", "#/player/ann" */
void app_go(const char *route);
/* a screen's address changed to this (for a reload), without moving */
void app_mark(const char *route, int replace);
void app_signed_in(const char *name);
void app_reconnect(void);       /* a new connection, quietly, as after a sign-in that was cancelled */
int auth_try_key(void);         /* signs in with the key kept on this machine; 0 when there is none */
void auth_frame_begin(void);
void auth_frame_end(void);
void app_sign_out(void);
/* the server's time now, in seconds since 1970, or 0 when not known */
double app_now(void);
/* "2026-11-23T14:05:09Z" as "just now", "5 min ago", "3 h ago", "2 d ago" or "Nov 23" */
void app_ago(const char *iso, char *out, int size);
void app_secs(long s, char *out, int size);    /* "4:05", "2h 10m", "1d 3h" */
/* sounds, when the player has them on */
void app_sound(int which);
int app_motion(void);           /* animations are wanted */

/* the bar at the top of every screen but a table; returns where the screen's content starts */
float app_bar(const char *crumb, const char *crumb_route, const char *here);
/* the screen's content area under the bar */
typedef struct { float x, y, w, h; } app_area;

/* a card: a box with a title, as tall as what was drawn in it the last time. card_begin returns where its contents
 * start; card_end, given where they ended, keeps the height for the next frame. */
float card_begin(int id, float x, float y, float w, const char *title, const char *note);
float card_end(int id, float y);

/* a player's name that opens their profile, in text that wraps */
#define APP_LINK(name) ui_id("player", app_link_hash(name))
int app_link_hash(const char *name);
/* draws segments with ui_rich; a name pressed opens its profile */
float app_rich(const ui_seg *segs, int n, float x, float y, float w, float size, int draw);

/* windows over the screen */
typedef void (*app_answer_fn)(int yes);
void app_confirm(const char *title, const char *text, const char *yes, int danger, app_answer_fn fn);
typedef void (*app_letter_fn)(char letter);     /* 0: none chosen */
void app_ask_letter(app_letter_fn fn);
void app_motd(void);
/* a game Play has no board for yet: its buttons say so, and pressing one opens this window */
#define APP_NOT_HERE "ParlorNet Play has no board for this game. You can play it on the classic web pages, by telnet or with one of its own programs."
void app_not_here(const char *game);
/* the window of text that scrolls: open it with a title, then add its lines (an empty line is a gap) */
void app_text_open(const char *title);
void app_text_add(const char *line);
int app_text_is_open(void);
/* the server's terms and privacy statement, as text, in that window */
void app_show_terms(void);
/* the report window: name may be "" and tid is the table, or "-" for the one the player was at last */
void app_report_open(const char *name, const char *tid);
int app_report_is_open(void);
/* the players this player ignores (IGN), and the privacy options (PRV) */
void app_ignores_ask(void);
int app_ignored(const char *name);
void app_ignore_set(const char *name, int on);
void safety_settings_ask(void);
float safety_settings(float x, float y, float w, int draw);
int safety_is_open(void);
void safety_draw(void);
const char *auth_info(void);
int app_modal_open(void);       /* a window is up over the screen */
void profile_open(const char *name, const char *saved);
void profile_draw(void);
int profile_is_open(void);
void settings_open(void);
void settings_draw(void);
int settings_is_open(void);
void app_slow_forget(void);             /* for the tests (the window about a slow computer) */
void settings_push_state(int state, const char *kinds);
void settings_push_error(const char *text);

/* the screens */
void signin_show(const char *msg, int good);
void signin_draw(app_area a);
int signin_key(int key, int mods);
void signin_cred(const char *name, const char *secret);
void signin_cred_cancel(void);
void signin_stay(int on);
int signin_stay_is(void);       /* whether Stay signed in is checked now */
void auth_change_password(void);
void auth_draw(void);
int auth_is_open(void);

void lobby_open(int screen);
void lobby_close(void);
void lobby_draw(app_area a);
void lobby_timer(int id);
void lobby_visible(void);

void table_open(const char *tid);
void table_close(void);
void table_draw(void);
int table_layout(char *out, int size);
int table_spots(char *out, int size);
void table_timer(int id);
int table_key(int key, int mods, int intext);
void table_pointer_any(void);
void table_input(void);       /* a press or a key, before it is handled */
int table_wheel(float x, float y, float dx, float dy, int mods);
const char *table_id(void);
void table_bghome_changed(void);
void table_palette_changed(void);
void table_lost(void);

/* the timers' ids (pf_timer) */
#define T_RETRY 2
#define T_LOBBY 10
#define T_FEED 11
#define T_POLL 20
#define T_CLOCK 21
#define T_TURNS 22
#define T_CHK 23
#define T_GAME 24
#define T_ANIM 25

/* sizes */
#define APP_BAR 54
#define APP_PLAIN_LINK "Use the plain web pages"


#endif
