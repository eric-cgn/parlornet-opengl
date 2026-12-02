/* A platform for the native tests: a surface of a set size, a clock the test moves, storage in memory, and glyphs
 * drawn as plain boxes, the same on every machine. */
#include <string.h>
#include "../core/platform.h"
#include "null_platform.h"

int np_w = 800, np_h = 600, np_redraws, np_open = 1, np_feats = 0;
float np_scale = 1;
double np_now;
char np_sent[64][96];
int np_nsent;
char np_said[256];
static char keys[64][40], vals[64][128];
static int nkeys;

int pf_has(int f) { return (np_feats & f) != 0; }
void pf_size(int *w, int *h, float *s) { *w = np_w; *h = np_h; *s = np_scale; }
void pf_redraw(void) { np_redraws++; }
double pf_now_ms(void) { return np_now; }
void pf_timer(int id, int ms) { (void)id; (void)ms; }
void pf_conn_open(void) {}
void pf_conn_send(const char *line) { if (np_nsent < 64) strcpy(np_sent[np_nsent++], line); }
void pf_conn_close(void) {}
int pf_conn_open_now(void) { return np_open; }
int pf_store_get(const char *k, char *out, int size) {
    int i;
    for (i = 0; i < nkeys; i++) if (keys[i][0] && !strcmp(keys[i], k)) { strncpy(out, vals[i], size - 1); out[size - 1] = 0; return (int)strlen(out); }
    return -1;
}
void pf_store_set(const char *k, const char *v) {
    int i, free_slot = -1;
    for (i = 0; i < nkeys && strcmp(keys[i], k); i++) if (!keys[i][0] && free_slot < 0) free_slot = i;
    if (!v) { if (i < nkeys) keys[i][0] = 0; return; }       /* removed, as the platforms do: the slot is empty */
    if (i == nkeys) {
        if (free_slot >= 0) i = free_slot;
        else if (nkeys < 64) nkeys++;
        else return;
        strcpy(keys[i], k);
    }
    strncpy(vals[i], v, sizeof vals[i] - 1);
    vals[i][sizeof vals[i] - 1] = 0;
}
void pf_sound(int w) { (void)w; }
int np_full;
void pf_fullscreen(int on) { np_full = on; }
int pf_is_fullscreen(void) { return np_full; }
void pf_text_begin(const char *v, int k, int m, const char *l, int x, int y, int w, int h) { (void)v; (void)k; (void)m; (void)l; (void)x; (void)y; (void)w; (void)h; }
void pf_text_place(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void pf_text_end(void) {}
void pf_say(const char *t) { strncpy(np_said, t, sizeof np_said - 1); }
void pf_label(const char *t) { (void)t; }
/* each glyph a box of 0.5 by 0.7 of the size, its advance 0.6 of it; a space is empty */
int pf_glyphs(int px, int face, int weight, const unsigned *codes, int count, unsigned char *mask, int w, int max_h, int cell_h,
              int *x, int *y, int *cw, int *adv64) {
    int i, X = 0, Y = 0, adv = px * 6 / 10;
    (void)weight; (void)face;
    for (i = 0; i < count; i++) {
        int c = adv + 4, a, b;
        if (X + c > w) { X = 0; Y += cell_h; }
        if (Y + cell_h > max_h) return -1;
        x[i] = X; y[i] = Y; cw[i] = c; adv64[i] = adv * 64;
        if (codes[i] != ' ')
            for (b = cell_h / 2 - px * 35 / 100; b < cell_h / 2 + px * 35 / 100; b++)
                for (a = 2; a < 2 + px / 2; a++) mask[(Y + b) * w + X + a] = 255;
        X += c;
    }
    return Y + cell_h;
}
char np_classic[64], np_terms[64], np_url[200];
char np_host[64], np_classic_fb[64], np_terms_fb[64];
void pf_open_url(const char *u) { strncpy(np_url, u, sizeof np_url - 1); }
char np_mirror[4096];
void pf_mirror(const char *items) { strncpy(np_mirror, items, sizeof np_mirror - 1); }
int np_cursor;                 /* the shape the core last asked for */
void pf_cursor(int shape) { np_cursor = shape; }
int np_keep;                   /* 1: the platform says it keeps the picture from one frame to the next */
char np_detail[16], np_large[16], np_stay[16];
int pf_param(const char *name, char *out, int size) {
    if (!strcmp(name, "keep") && np_keep && size > 1) { strcpy(out, "1"); return 1; }
    if (!strcmp(name, "detail") && np_detail[0] && (int)strlen(np_detail) < size) { strcpy(out, np_detail); return (int)strlen(np_detail); }
    if (!strcmp(name, "large") && np_large[0] && (int)strlen(np_large) < size) { strcpy(out, np_large); return (int)strlen(np_large); }
    if (!strcmp(name, "stay") && np_stay[0] && (int)strlen(np_stay) < size) { strcpy(out, np_stay); return (int)strlen(np_stay); }
    if (!strcmp(name, "classic") && np_classic[0] && (int)strlen(np_classic) < size) { strcpy(out, np_classic); return (int)strlen(np_classic); }
    if (!strcmp(name, "terms") && np_terms[0] && (int)strlen(np_terms) < size) { strcpy(out, np_terms); return (int)strlen(np_terms); }
    if (!strcmp(name, "host") && np_host[0]) { strcpy(out, np_host); return (int)strlen(np_host); }
    if (!strcmp(name, "classic_fallback") && np_classic_fb[0]) { strcpy(out, np_classic_fb); return (int)strlen(np_classic_fb); }
    if (!strcmp(name, "terms_fallback") && np_terms_fb[0]) { strcpy(out, np_terms_fb); return (int)strlen(np_terms_fb); }
    return -1;
}
void pf_fetch(int id, const char *path) { (void)id; (void)path; }
void pf_cred_open(int k, const char *n, const char *l, const char *b) { (void)k; (void)n; (void)l; (void)b; }
void pf_cred_place(int f, int x, int y, int w, int h) { (void)f; (void)x; (void)y; (void)w; (void)h; }
void pf_cred_close(void) {}
void pf_route_get(char *out, int size) { if (size) out[0] = 0; }
void pf_route_set(const char *r, int rep) { (void)r; (void)rep; }
void pf_session_keep(const char *h) { (void)h; }
void pf_session_forget(void) {}
void pf_push_state(void) {}
void pf_push_on(const char *k) { (void)k; }
void pf_push_off(void) {}
void pf_push_kinds(const char *k) { (void)k; }
void pf_client(char *p, int ps, char *m, int ms) { strncpy(p, "ParlorNet Play", ps); m[0] = 0; (void)ms; }
