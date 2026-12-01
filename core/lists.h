/* ParlorNet Play's core: reading the server's lists. Tables (LIST, TABLE and CLIENT lines), turns (the TURN events of FEED and EVENTS),
 * the leaderboard (TOP) and a profile (PROFILE), and a turn's program and machine in words. */
#ifndef PN_LISTS_H
#define PN_LISTS_H

#include "pn_proto.h"

#define LST_TABLES 80
#define LST_SEATS 8
typedef struct {
    char id[12], key[24], rules[24], status[12];
    int filled, seats, pub, turn, nbots;
    char seated[LST_SEATS][16];
    int bot[LST_SEATS];
    char client[LST_SEATS][80];         /* what each seated player plays with, "with ... on ..." */
} lst_table;
/* the tables of a LIST reply; *more the tables not listed */
int lst_parse_tables(const pn_reply *r, lst_table *out, int max, int *more);
int lst_parse_table(const char *line, lst_table *t);

typedef struct {
    char tid[12], at[24], name[16], key[24], move[80], prog[48], mach[48];   /* key: the game, which a TURN event does not say */
    long seq;
    int seat;
} lst_turn;
int lst_parse_turns(const pn_reply *r, lst_turn *out, int max);

typedef struct { int rank, points, wins, draws, losses, resigns; char name[16]; } lst_score;
int lst_parse_top(const pn_reply *r, lst_score *out, int max);

#define LST_COUNTS 16
typedef struct { int n; char text[48]; } lst_count;
typedef struct {
    char name[16], pref[48];
    int has_score;
    lst_score score;
    lst_count games[LST_COUNTS], progs[LST_COUNTS], machs[LST_COUNTS];
    int ngames, nprogs, nmachs;
} lst_profile;
void lst_parse_profile(const pn_reply *r, lst_profile *p);

/* the line CLIENT seat text -> the seat and the text, or -1 for any other line and for a CLIENT with no text */
int lst_client(const char *line, char *text, int size);
/* a turn's program and machine as the classic pages say them: "with the Outland Gateway on a Macintosh", "with
 * ParlorNet Play in Firefox 132 on macOS", or "" when neither is known */
void lst_via(const char *prog, const char *mach, char *out, int size);

#endif
