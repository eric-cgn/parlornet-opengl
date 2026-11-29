/* ParlorNet Play for Mac OS 9: the platform layer, not written yet. Every function the core needs is here, empty,
 * so this folder compiles and links with the core and the interface stays honest. README.md says what each must
 * do. Drawing is Apple's OpenGL itself (PN_GL_NATIVE), which has all of OpenGL 1.1, so it has no functions here. */
#include "../core/platform.h"

int pf_has(int feature) { (void)feature; return 0; }
void pf_size(int *w, int *h, float *scale) { (void)w; (void)h; (void)scale; }
void pf_redraw(void) { }
double pf_now_ms(void) { return 0; }
void pf_timer(int id, int ms) { (void)id; (void)ms; }
void pf_conn_open(void) { }
void pf_conn_send(const char *line) { (void)line; }
void pf_conn_close(void) { }
int pf_conn_open_now(void) { return 0; }
int pf_store_get(const char *key, char *out, int size) { (void)key; (void)out; (void)size; return -1; }
void pf_store_set(const char *key, const char *value) { (void)key; (void)value; }
void pf_sound(int which) { (void)which; }
void pf_fullscreen(int on) { (void)on; }
int pf_is_fullscreen(void) { return 0; }
/* Native text entry (docs/platform.md, Typing): on Mac OS 9 a TextEdit record or a dialog edit item in a window over the rectangle, and pn_text, pn_key(Return) and pn_key(Escape) called from the event loop. */
void pf_text_begin(const char *value, int kind, int max, const char *label, int x, int y, int w, int h) { (void)value; (void)kind; (void)max; (void)label; (void)x; (void)y; (void)w; (void)h; }
void pf_text_place(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void pf_text_end(void) { }
void pf_say(const char *text) { (void)text; }
void pf_label(const char *text) { (void)text; }
int pf_glyphs(int px, int face, int weight, const unsigned *codes, int count, unsigned char *mask, int w, int max_h, int cell_h, int *x, int *y, int *cw, int *adv64) { (void)px; (void)face; (void)weight; (void)codes; (void)count; (void)mask; (void)w; (void)max_h; (void)cell_h; (void)x; (void)y; (void)cw; (void)adv64; return 0; }
void pf_mirror(const char *items) { (void)items; }
void pf_cursor(int shape) { (void)shape; }
/* The native clients start at the "high" graphics detail (docs/platform.md). A player with an older card picks "low" in Settings. */
int pf_param(const char *name, char *out, int size) {
    if (name[0] == 'd' && size > 4) { out[0] = 'h'; out[1] = 'i'; out[2] = 'g'; out[3] = 'h'; out[4] = 0; return 4; }
    return -1;
}
void pf_fetch(int id, const char *path) { (void)id; (void)path; }
void pf_open_url(const char *url) { (void)url; }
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

/* The program: the Toolbox set up, a window with an AGL context, then pn_start() and an event loop that calls
 * pn_frame(), pn_pointer(), pn_key() and pn_timer(), and gives what Open Transport reads to pn_conn_bytes(). */
int main(void) {
    pn_start();
    pn_frame();
    return 0;
}
