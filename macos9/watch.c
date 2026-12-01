/* Mac OS 9 platform: what the OpenGL driver of the PowerBook Air looks at to decide that the window's own pixels, and not
 * the frame, are to be shown for a moment (its "hold"), and when the window's place has really changed. The driver
 * compares, every 30 milliseconds, the front window, whether a menu is down, and the size and bounding box of the window's
 * visible region with what they were at the last swap. This file keeps the same comparison, so that the program can count
 * how often each one differs and say so in the title bar. It needs no Toolbox, so the tests build it. */
#include <stdio.h>
#include <string.h>
#include "logic.h"

void pm_watch_baseline(pm_watch *w, const pm_view *v) {
    w->base = *v;
    w->have = 1;
}

int pm_watch_sample(pm_watch *w, const pm_view *v, int menu_down) {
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
    return bits;
}

void pm_watch_text(const pm_watch *w, char *out, int size) {
    snprintf(out, (size_t)size, "driver holds: front %ld, menu %ld, region %ld of %ld looks",
             w->front, w->menu, w->region, w->samples);
}

/* The window's size and place on the screen, which are what the context has to be told about. The visible region
 * is part of it, since a driver that clips by it needs to know when it changed. */
int pm_view_same(const pm_view *a, const pm_view *b) {
    return a->left == b->left && a->top == b->top && a->width == b->width && a->height == b->height &&
           a->vis_size == b->vis_size && a->vis_top == b->vis_top && a->vis_left == b->vis_left &&
           a->vis_bottom == b->vis_bottom && a->vis_right == b->vis_right;
}
