/* ParlorNet Play's core: the confetti that falls when the player wins a game. */
#ifndef PN_CONFETTI_H
#define PN_CONFETTI_H

#define CONFETTI_MS 3000        /* how long it falls */
#define CONFETTI_MAX 60         /* the most pieces at once; the lowest graphics detail draws half as many */

/* Whether an END event (its fields as the table reads them, TAB between) says that the player in seat won. A win by the
 * seat, and nothing else: a loss, a draw, a table that closed, and a watcher (seat below 0) are all 0. */
int confetti_wins(const char *end_event, int seat);

/* Starts it at now (milliseconds), replacing any that is falling, and stops it. */
void confetti_start(double now);
void confetti_stop(void);
/* Whether it is falling at now, and how many pieces it draws. */
int confetti_active(double now);
int confetti_pieces(void);

/* Draws what falls at now over the surface, and asks for the next frame while it does. Returns the pieces drawn. */
int confetti_draw(double now);

#endif
