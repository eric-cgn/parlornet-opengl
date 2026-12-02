/* Mac OS 9 platform: what the OpenGL driver of the PowerBook Air looks at to decide that the window's own pixels, and not
 * the frame, are to be shown for a moment (its "hold"), and when the window's place has really changed. The driver
 * compares, every 30 milliseconds at interrupt time, the front window, whether a menu is down, and the size and bounding
 * box of the window's visible region with what they were at the last swap. The program makes the same looks from a timer
 * of its own at interrupt time (main.c) and gives them to this file, which counts the looks that differ and keeps each run
 * of them: when it began, how long it lasted, what differed, and which program was running at its first look. The
 * driver shows the window's own pixels for a run of 50 milliseconds or more. It needs no Toolbox, so the tests build it.
 * pm_watch_look runs at interrupt time, so it only reads and writes memory that is already there. */
#include <stdio.h>
#include <string.h>
#include "logic.h"

void pm_watch_baseline(pm_watch *w, const pm_view *v) {
    w->have = 0;                         /* the timer skips its look while the thing to compare with is being written */
    w->base = *v;
    w->have = 1;
}

static void run_end(pm_watch *w) {
    long ms = w->cur.looks * PM_WATCH_MS;
    if (ms >= PM_WATCH_SHOWN_MS) w->shown++;
    if (ms > w->longest) w->longest = ms;
    w->done[w->done_n % PM_WATCH_RUNS] = w->cur;
    w->done_n++;
    w->in = 0;
}

int pm_watch_look(pm_watch *w, const pm_view *v, int menu_down, long tick, int flags, const unsigned char *app) {
    int bits = 0;
    if (!w->have) return 0;
    w->samples++;
    if (v->front != w->base.front) bits |= PM_WATCH_FRONT;
    if (menu_down) bits |= PM_WATCH_MENU;
    if (v->vis_size != w->base.vis_size || v->vis_top != w->base.vis_top || v->vis_left != w->base.vis_left ||
        v->vis_bottom != w->base.vis_bottom || v->vis_right != w->base.vis_right) bits |= PM_WATCH_REGION;
    if (bits & PM_WATCH_FRONT) w->front++;
    if (bits & PM_WATCH_MENU) w->menu++;
    if (bits & PM_WATCH_REGION) w->region++;
    if (bits) w->any++;
    if (bits) {
        if (!w->in) {
            int i, n = app ? app[0] : 0;
            w->in = 1;
            w->runs++;
            memset(&w->cur, 0, sizeof w->cur);
            w->cur.start = tick;
            w->cur.front = v->front;
            w->cur.base_front = w->base.front;
            w->cur.vis_size = v->vis_size;
            w->cur.vis_top = v->vis_top;
            w->cur.vis_left = v->vis_left;
            w->cur.vis_bottom = v->vis_bottom;
            w->cur.vis_right = v->vis_right;
            if (n > (int)sizeof w->cur.app - 1) n = (int)sizeof w->cur.app - 1;
            for (i = 0; i < n; i++) w->cur.app[i] = (char)app[1 + i];
            w->cur.app[n] = 0;
        }
        w->cur.looks++;
        w->cur.bits |= bits;
        w->cur.flags |= flags;
        w->cur.end = tick;
    } else if (w->in) {
        run_end(w);
    }
    w->last_tick = tick;
    return bits;
}

int pm_watch_next(pm_watch *w, pm_watch_run *out) {
    if (w->read_n >= w->done_n) return 0;
    if (w->done_n - w->read_n > PM_WATCH_RUNS) w->read_n = w->done_n - PM_WATCH_RUNS;    /* the oldest were written over */
    *out = w->done[w->read_n % PM_WATCH_RUNS];
    w->read_n++;
    return 1;
}

void pm_watch_run_text(const pm_watch_run *r, char *out, int size) {
    snprintf(out, (size_t)size, "%ld ms (%ld looks)%s%s%s, %s running, front window %lx (was %lx), region %d,%d to %d,%d size %d%s%s",
             r->looks * PM_WATCH_MS, r->looks, (r->bits & PM_WATCH_FRONT) ? ", front window" : "", (r->bits & PM_WATCH_MENU) ? ", menu" : "",
             (r->bits & PM_WATCH_REGION) ? ", region" : "", r->app[0] ? r->app : "no program", (unsigned long)r->front,
             (unsigned long)r->base_front, r->vis_left, r->vis_top, r->vis_right, r->vis_bottom, r->vis_size,
             (r->flags & PM_WATCH_IN_UPDATE) ? ", during this program's update" : "",
             r->looks * PM_WATCH_MS >= PM_WATCH_SHOWN_MS ? ", long enough to show" : "");
}

void pm_watch_text(const pm_watch *w, long now, char *out, int size) {
    char last[40];
    if (w->done_n > 0) {
        const pm_watch_run *r = &w->done[(w->done_n - 1) % PM_WATCH_RUNS];
        snprintf(last, sizeof last, ", the last %ld s ago", (now - r->end) / 60);
    } else last[0] = 0;
    snprintf(out, (size_t)size, "driver watch: %ld of %ld looks differed (front %ld, menu %ld, region %ld)\nruns of them: %ld, %ld of 50 ms or more, longest %ld ms%s",
             w->any, w->samples, w->front, w->menu, w->region, w->runs, w->shown, w->longest, last);
}

/* The window's size and place on the screen, which are what the context has to be told about. The visible region
 * is part of it, since a driver that clips by it needs to know when it changed. */
int pm_view_same(const pm_view *a, const pm_view *b) {
    return a->left == b->left && a->top == b->top && a->width == b->width && a->height == b->height &&
           a->vis_size == b->vis_size && a->vis_top == b->vis_top && a->vis_left == b->vis_left &&
           a->vis_bottom == b->vis_bottom && a->vis_right == b->vis_right;
}
