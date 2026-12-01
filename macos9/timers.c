/* Mac OS 9 platform: the core's timers. See logic.h. A timer id is a small number, so the timers sit in a table
 * indexed by it. */
#include "logic.h"

static double due[PM_TIMERS];
static char on[PM_TIMERS];

void pm_timer_set(int id, double due_ms) {
    if (id < 0 || id >= PM_TIMERS) return;
    due[id] = due_ms;
    on[id] = 1;
}

int pm_timer_pop(double now_ms) {
    int i, best = -1;
    for (i = 0; i < PM_TIMERS; i++)
        if (on[i] && due[i] <= now_ms && (best < 0 || due[i] < due[best])) best = i;
    if (best >= 0) on[best] = 0;
    return best;
}

double pm_timer_wait(double now_ms) {
    int i;
    double w = -1;
    for (i = 0; i < PM_TIMERS; i++) {
        double d = due[i] - now_ms;
        if (!on[i]) continue;
        if (d < 0) d = 0;
        if (w < 0 || d < w) w = d;
    }
    return w;
}
