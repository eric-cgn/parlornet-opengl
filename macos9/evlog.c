/* Mac OS 9 platform: a ring of the last events the program received and the last calls it made that can paint or invalidate,
 * with the time in ticks, so that a flicker can be matched to what the system did at that moment. Null events are only
 * counted. A call that comes many times in a row, such as the swap, is one line with a count and the tick of the last one.
 * The ring is written out as plain text with Mac line ends. A line of the driver's watch is added when its run of looks
 * ends, with the tick when the run began, so it can come after lines that are later than it. It needs no Toolbox, so the tests build it. */
#include <stdio.h>
#include <string.h>
#include "logic.h"

#define EV_RING 300
#define EV_UPDATES 64

typedef struct { long tick, last, count; char kind[12]; char text[200]; } ev;
static ev ring[EV_RING];
static long head, total;                 /* head: the next place; total: how many lines were ever added */
static long nulls;                       /* null events, which are not kept */
static long updates[EV_UPDATES];         /* the ticks of the last update events */
static long nupdates, update_total;

void pm_evlog_clear(void) {
    head = total = nulls = nupdates = update_total = 0;
}

void pm_evlog_null(void) { nulls++; }

static void put(ev *e, const char *kind, const char *text) {
    strncpy(e->kind, kind, sizeof e->kind - 1);
    e->kind[sizeof e->kind - 1] = 0;
    strncpy(e->text, text ? text : "", sizeof e->text - 1);
    e->text[sizeof e->text - 1] = 0;
}

void pm_evlog_add(long tick, const char *kind, const char *text) {
    ev *e = &ring[head];
    e->tick = e->last = tick;
    e->count = 1;
    put(e, kind, text);
    head = (head + 1) % EV_RING;
    total++;
    if (!strcmp(kind, "update")) {
        updates[update_total % EV_UPDATES] = tick;
        update_total++;
        if (nupdates < EV_UPDATES) nupdates++;
    }
}

void pm_evlog_repeat(long tick, const char *kind, const char *text) {
    ev *e = &ring[(head + EV_RING - 1) % EV_RING];
    if (total > 0 && !strcmp(e->kind, kind)) {
        e->count++;
        e->last = tick;
        put(e, kind, text);              /* the line says what the last of them was */
        return;
    }
    pm_evlog_add(tick, kind, text);
}

long pm_evlog_count(void) { return total < EV_RING ? total : EV_RING; }

/* how many update events came in the last window ticks before now */
long pm_evlog_updates_within(long now, long window) {
    long i, n = 0;
    for (i = 0; i < nupdates; i++) if (now - updates[i] <= window) n++;
    return n;
}

/* ticks since the last update event, or -1 when there was none */
long pm_evlog_since_update(long now) {
    long last = -1, i;
    for (i = 0; i < nupdates; i++) if (last < 0 || updates[i] > last) last = updates[i];
    return last < 0 ? -1 : now - last;
}

long pm_evlog_text(char *out, long max) {
    long n = pm_evlog_count(), i, o = 0;
    int w;
    if (max < 1) return 0;
    w = snprintf(out, (size_t)max, "ParlorNet Play events: the last %ld lines of %ld, %ld null events not kept, %ld update events\r"
                 "tick (60 a second), what, details\r", n, total, nulls, update_total);
    o = w < 0 ? 0 : (w < max ? w : max - 1);
    for (i = 0; i < n && o < max - 1; i++) {
        const ev *e = &ring[(head - n + i + EV_RING * 2) % EV_RING];
        if (e->count > 1)
            w = snprintf(out + o, (size_t)(max - o), "%ld\t%s\t%s (%ld times, the last at %ld)\r", e->tick, e->kind, e->text, e->count, e->last);
        else
            w = snprintf(out + o, (size_t)(max - o), "%ld\t%s\t%s\r", e->tick, e->kind, e->text);
        if (w < 0 || w >= max - o) break;
        o += w;
    }
    out[o] = 0;
    return o;
}
