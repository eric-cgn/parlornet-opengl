/* Mac OS 9 platform: the pointer. The program uses the system's pointer and gives it the shape the core asks for: the
 * Appearance Manager's theme cursors (the arrow, the I-beam, the crosshair, the open, closed and pointing hands), the
 * system's own I-beam and crosshair where there is no Appearance Manager, and the program's own pictures of the hands
 * as the last resort. The PowerBook Air's OpenGL driver in its direct copy cuts a box out of the frame around the
 * system's pointer, so in that mode, and with a driver that does not say which mode it uses, the program hides the
 * system's pointer over the window and draws its own into the frame. The system's pointer comes back whenever the
 * pointer leaves the window, a menu or dialog opens, or the program is put in the background, and when it quits. */
#include <Multiverse.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/pn_gl.h"
#include "mac.h"
#include "logic.h"

static int hidden;

void pm_cursor_hide(void) {
    if (!hidden) { HideCursor(); hidden = 1; pm_trace("call", "HideCursor"); }
}

void pm_cursor_show(void) {
    if (hidden) { ShowCursor(); hidden = 0; pm_trace("call", "ShowCursor"); }
}

int pm_cursor_hidden(void) { return hidden; }

/* SetThemeCursor, found in AppearanceLib when the program first sets a shape */
static long (*p_set_theme_cursor)(unsigned long);
static int theme_looked;
static int sys_shape = -1;              /* the shape the system's pointer has, or -1 when not known */
static Cursor own_cursors[8];

static void find_theme_cursor(void) {
    ConnectionID lib;
    Ptr main_addr, where = 0;
    SymClass cls;
    Str255 err;
    theme_looked = 1;
    if (GetSharedLibrary("\pAppearanceLib", kPowerPCArch, kReferenceCFrag, &lib, &main_addr, err)) return;
    if (FindSymbol(lib, "\pSetThemeCursor", &where, &cls) || !where) return;
    p_set_theme_cursor = (long (*)(unsigned long))where;
}

/* The system's pointer gets the shape, unless it has it already. */
void pm_cursor_system(int shape) {
    int classic;
    if (shape == sys_shape) return;
    sys_shape = shape;
    if (!theme_looked) find_theme_cursor();
    if (p_set_theme_cursor && p_set_theme_cursor((unsigned long)pm_theme_cursor(shape)) == 0) { pm_trace("call", "SetThemeCursor"); return; }
    classic = pm_classic_cursor(shape);
    if (classic == 0) { SetCursor(&qd.arrow); return; }
    if (classic > 0) {
        CursHandle h = GetCursor((short)classic);
        if (h && *h) { HLock((Handle)h); SetCursor(*h); HUnlock((Handle)h); return; }
    }
    if (shape >= 0 && shape < 8) {
        Cursor *c = &own_cursors[shape];
        unsigned short data[16], mask[16];
        int hx, hy, i;
        if (pm_shape_cursor(shape, data, mask, &hx, &hy)) {
            for (i = 0; i < 16; i++) { c->data[i] = (short)data[i]; c->mask[i] = (short)mask[i]; }
            c->hotSpot.h = (short)hx;
            c->hotSpot.v = (short)hy;
            SetCursor(c);
            return;
        }
    }
    SetCursor(&qd.arrow);
}

/* The next pm_cursor_system sets the shape again, as after a dialog or another program changed the pointer. */
void pm_cursor_forget(void) { sys_shape = -1; }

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
