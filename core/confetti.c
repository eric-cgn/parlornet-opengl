/* ParlorNet Play's core: the confetti that falls when the player wins a game. It lasts three seconds. Each piece is a
 * small flat rectangle that falls from the top of the surface and tumbles by changing its width, so it is drawn with
 * the same filled rectangles as a button and costs about as much as a few buttons would. Where a piece is at any moment is worked out
 * from the time since the start, so a slow machine that draws fewer frames shows the same fall. It draws nothing that
 * takes the pointer, so every control under it works while it falls. */
#include <math.h>
#include "platform.h"
#include "gfx.h"
#include "str.h"
#include "ui.h"
#include "confetti.h"

static double started = -1e9;

int confetti_wins(const char *end_event, int seat) {
    s_words w;
    if (seat < 0 || !end_event) return 0;
    s_split(&w, end_event);
    return s_eq(s_word(&w, 0), "END") && s_eq(s_word(&w, 1), "win") && s_isnum(s_word(&w, 2)) && (int)s_num(s_word(&w, 2)) == seat;
}

void confetti_start(double now) { started = now; }
void confetti_stop(void) { started = -1e9; }
int confetti_active(double now) { return now >= started && now - started < CONFETTI_MS; }
int confetti_pieces(void) { return gx_detail() == GX_LOW ? CONFETTI_MAX / 2 : CONFETTI_MAX; }

/* a number from 0 up to 1 that belongs to piece i and to what it is for (k) */
static float part(unsigned i, unsigned k) {
    unsigned x = (i + 1) * 2654435761u ^ (k + 1) * 40503u;
    x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
    return (float)(x & 0xffff) / 65536.0f;
}

int confetti_draw(double now) {
    static const unsigned COLOR[6] = {0xf4c542, 0xe8505b, 0x4fb3e8, 0x6fd08c, 0xc77dff, 0xf4efe5};
    float s = ui_scale(), W = gx_w(), H = gx_h(), t = (float)(now - started), fade = 1;
    int i, n = confetti_pieces(), drawn = 0;
    if (!confetti_active(now)) return 0;
    if (t > CONFETTI_MS - 500) fade = (CONFETTI_MS - t) / 500.0f;
    for (i = 0; i < n; i++) {
        /* each starts within the first 0.6 seconds and takes 1.4 to 2.3 seconds to cross the surface, so all are gone by 2.9 */
        float delay = part((unsigned)i, 0) * 600.0f, fall = 1400.0f + part((unsigned)i, 1) * 900.0f, u, size, x, y, w, phase;
        if (t < delay) continue;
        u = (t - delay) / fall;
        if (u >= 1) continue;
        size = (8.0f + part((unsigned)i, 2) * 6.0f) * s;
        phase = part((unsigned)i, 3) * 6.2832f;
        x = part((unsigned)i, 4) * W + (float)sin(u * 6.2832f * 1.5f + phase) * 22.0f * s;
        y = -size + u * (H + 2 * size);
        /* tumbling: the width follows the turn of the piece, never under a point and a half */
        w = size * (float)fabs(cos(t / (120.0f + part((unsigned)i, 5) * 160.0f) + phase));
        if (w < 1.5f * s) w = 1.5f * s;
        gx_fill(x - w / 2, y - size * 0.8f, w, size * 1.6f, COLOR[(int)(part((unsigned)i, 6) * 6.0f) % 6], 0.95f * fade, 0);
        drawn++;
    }
    pf_redraw();
    return drawn;
}
