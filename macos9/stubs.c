/* Mac OS 9 platform: stand-ins for the parts that are written in later files, so the program links and runs without
 * them. The preferences stay in memory, there is no sound, and the glyphs come back empty. */
#include "../core/platform.h"
#include "mac.h"

void pm_prefs_load(void) { }
void pf_store_set(const char *key, const char *value) { pm_store_set(key, value); }
int pf_store_get(const char *key, char *out, int size) { return pm_store_get(key, out, size); }

void pm_sound_start(void) { }
void pm_sound_stop(void) { }
void pf_sound(int which) { (void)which; }

int pf_glyphs(int px, int face, int weight, const unsigned *codes, int count, unsigned char *mask, int w, int max_h,
              int cell_h, int *x, int *y, int *cw, int *adv64) {
    (void)px; (void)face; (void)weight; (void)codes; (void)count; (void)mask; (void)w; (void)max_h; (void)cell_h;
    (void)x; (void)y; (void)cw; (void)adv64;
    return -1;
}
