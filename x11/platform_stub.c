/* ParlorNet Play for X11: the platform layer, not written yet. Every function the core needs is here, empty, so this
 * folder compiles and links with the core and the interface stays honest. README.md says what each must do. Drawing is
 * the system's OpenGL (libGL, with a GLX context), through the calls of core/pn_gl.h (PN_GL_NATIVE), so it has no
 * functions here. The comments name what each function would use. */
#include "../core/platform.h"

/* what this platform has: links (XDG open), full screen (_NET_WM_STATE_FULLSCREEN), native text entry (PF_TEXT, below) */
int pf_has(int feature) { (void)feature; return 0; }
/* the window's size from XGetGeometry, with a scale of 1 */
void pf_size(int *w, int *h, float *scale) { (void)w; (void)h; (void)scale; }
/* asks for a frame: an Expose event to the window, or a flag the event loop reads before it blocks */
void pf_redraw(void) { }
/* clock_gettime(CLOCK_MONOTONIC), or gettimeofday on a system without it */
double pf_now_ms(void) { return 0; }
/* a timer list kept by the event loop, which waits in select() on the connection and the X socket with the nearest due time as its timeout */
void pf_timer(int id, int ms) { (void)id; (void)ms; }
/* a BSD socket to the parlor's native port, connected without blocking, and watched in the same select() */
void pf_conn_open(void) { }
void pf_conn_send(const char *line) { (void)line; }
void pf_conn_close(void) { }
int pf_conn_open_now(void) { return 0; }
/* a settings file in $HOME (~/.parlornet-play), one key and value a line */
int pf_store_get(const char *key, char *out, int size) { (void)key; (void)out; (void)size; return -1; }
void pf_store_set(const char *key, const char *value) { (void)key; (void)value; }
/* /dev/audio or OSS where there is one, else nothing */
void pf_sound(int which) { (void)which; }
/* the window manager's _NET_WM_STATE_FULLSCREEN message, with a window without borders where the manager lacks it */
void pf_fullscreen(int on) { (void)on; }
int pf_is_fullscreen(void) { return 0; }
/* Native text entry (docs/platform.md, Typing): XIM or XIC with XmbLookupString for the keyboard and the input method's composition, drawn by the core, so
 * pn_text gets the text as it is edited and pn_key(Return) and pn_key(Escape) come from the same key events. A toolkit's text widget is not used. */
void pf_text_begin(const char *value, int kind, int max, const char *label, int x, int y, int w, int h) { (void)value; (void)kind; (void)max; (void)label; (void)x; (void)y; (void)w; (void)h; }
void pf_text_place(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void pf_text_end(void) { }
/* nothing: X11 has no screen reader the program can serve */
void pf_say(const char *text) { (void)text; }
void pf_label(const char *text) { (void)text; }
/* the faces drawn with Xft or with core X fonts (XLoadQueryFont and XDrawString into a Pixmap, read back with XGetImage) into the coverage image */
int pf_glyphs(int px, int face, int weight, const unsigned *codes, int count, unsigned char *mask, int w, int max_h, int cell_h, int *x, int *y, int *cw, int *adv64) { (void)px; (void)face; (void)weight; (void)codes; (void)count; (void)mask; (void)w; (void)max_h; (void)cell_h; (void)x; (void)y; (void)cw; (void)adv64; return 0; }
void pf_mirror(const char *items) { (void)items; }
/* XDefineCursor with the standard cursor font */
void pf_cursor(int shape) { (void)shape; }
/* The native clients start at the "high" graphics detail (docs/platform.md). A player with an older card picks "low" in Settings. */
int pf_param(const char *name, char *out, int size) {
    if (name[0] == 'd' && size > 4) { out[0] = 'h'; out[1] = 'i'; out[2] = 'g'; out[3] = 'h'; out[4] = 0; return 4; }
    return -1;
}
void pf_fetch(int id, const char *path) { (void)id; (void)path; }
/* fork and exec of xdg-open, or of $BROWSER */
void pf_open_url(const char *url) { (void)url; }
/* no sign-in form of the platform's own: PF_CREDENTIALS is not set, and the core's own fields are used */
void pf_cred_open(int kind, const char *name, const char *label, const char *button) { (void)kind; (void)name; (void)label; (void)button; }
void pf_cred_place(int field, int x, int y, int w, int h) { (void)field; (void)x; (void)y; (void)w; (void)h; }
void pf_cred_close(void) { }
void pf_route_get(char *out, int size) { (void)out; (void)size; }
void pf_route_set(const char *route, int replace) { (void)route; (void)replace; }
void pf_session_keep(const char *handle) { (void)handle; }
void pf_session_forget(void) { }
void pf_push_state(void) { }
void pf_push_on(const char *kinds) { (void)kinds; }
void pf_push_off(void) { }
void pf_push_kinds(const char *kinds) { (void)kinds; }
void pf_client(char *prog, int psize, char *mach, int msize) { (void)prog; (void)psize; (void)mach; (void)msize; }

/* The program: XOpenDisplay, a window with a GLX context (glXChooseVisual and glXCreateContext, double buffered, with
 * glXSwapBuffers after each pn_frame()), then pn_start() and an event loop that calls pn_pointer() for ButtonPress,
 * MotionNotify and ButtonRelease, pn_wheel() for buttons 4 and 5, pn_key(), pn_resize() for ConfigureNotify, pn_timer()
 * and pn_frame(), and gives what the socket reads to pn_conn_bytes(). */
int main(void) {
    pn_start();
    pn_frame();
    return 0;
}
