/* Mac OS 9 platform: the pointer. Over the window the system's pointer is hidden and the program draws its own into
 * the frame, because the OpenGL driver of some Macs cuts a box out of the frame around the system's pointer. The
 * system's pointer comes back whenever the pointer leaves the window, a menu or dialog opens, or the program is put in
 * the background, and when the program quits. */
#include <Multiverse.h>
#include "../core/platform.h"
#include "../core/pn_gl.h"
#include "mac.h"

static int hidden;

void pm_cursor_hide(void) {
    if (!hidden) { HideCursor(); hidden = 1; pm_trace("call", "HideCursor"); }
}

void pm_cursor_show(void) {
    if (hidden) { ShowCursor(); hidden = 0; pm_trace("call", "ShowCursor"); }
}

int pm_cursor_hidden(void) { return hidden; }

/* The pointer's rectangles, two arrays of triangles with two floats to a vertex, one for each color. */
static float black_v[PM_SHAPE_RUNS * 12];
static float white_v[PM_SHAPE_RUNS * 12];

static int add_rect(float *v, int n, float x, float y, float w, float h) {
    float *p = v + n * 2;
    p[0] = x;     p[1] = y;
    p[2] = x + w; p[3] = y;
    p[4] = x;     p[5] = y + h;
    p[6] = x + w; p[7] = y;
    p[8] = x + w; p[9] = y + h;
    p[10] = x;    p[11] = y + h;
    return n + 6;
}

/* Draws the shape with its hot spot at (x, y), in the window's pixels from the top left, over the frame that was just
 * drawn. It leaves the state the core sets at the start of each frame as it finds it, except for what it turns off. */
void pm_cursor_draw(int shape, int x, int y, int w, int h) {
    pm_run runs[PM_SHAPE_RUNS];
    int n, i, nb = 0, nw = 0, hx, hy;
    n = pm_shape_runs(shape, runs, PM_SHAPE_RUNS, &hx, &hy);
    for (i = 0; i < n; i++) {
        float rx = (float)(x - hx + runs[i].x), ry = (float)(y - hy + runs[i].y);
        if (runs[i].white) nw = add_rect(white_v, nw, rx, ry, (float)runs[i].w, 1);
        else nb = add_rect(black_v, nb, rx, ry, (float)runs[i].w, 1);
    }
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, w, h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisableClientState(GL_NORMAL_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    if (nw) { glColor4f(1, 1, 1, 1); glVertexPointer(2, GL_FLOAT, 0, white_v); glDrawArrays(GL_TRIANGLES, 0, nw); }
    if (nb) { glColor4f(0, 0, 0, 1); glVertexPointer(2, GL_FLOAT, 0, black_v); glDrawArrays(GL_TRIANGLES, 0, nb); }
}
