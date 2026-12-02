/* Mac OS 9 platform: what the core asks of the platform that is answered in a line or two. The window, the clock and the
 * pointer are in main.c, the connection in net.c and conn.c, storage in prefs.c, sound in sound.c, glyphs in glyphs.c. */
#include <Multiverse.h>
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "mac.h"
#include "logic.h"
#include "openurl.h"

#include "version.h"

/* The Mac has no sign-in form of its own, no notifications while the program is closed, no address for each screen, no
 * session kept for it, and no files from the parlor. Typing is the core's own. Its mouse has no wheel that a program with no
 * scroll bars can hear, so a drag and the keys scroll. It can fill the screen (main.c). It opens links when Internet Config
 * names a default browser, which is looked up once, the first time the core asks (when it starts). */
int pf_has(int feature) { return feature == PF_SCROLL_BY_HAND || feature == PF_FULLSCREEN || (feature == PF_LINKS && pm_open_url_ready()); }

/* The native clients start at the "high" graphics detail (docs/platform.md), with Large textures off and Stay signed in
 * unchecked, which is what answering nothing for "large" and "stay" means. The player's own choice, which Settings
 * stores, comes first, and the program never changes it. Mac OS 9 has no setting for less motion. The addresses of the
 * parlor's pages come from the server (the core asks SERVICES), and openurl.c has the addresses to use when it says nothing. */
int pf_param(const char *name, char *out, int size) {
    int which = !strcmp(name, "classic_fallback") ? PM_PAGE_CLASSIC : !strcmp(name, "terms_fallback") ? PM_PAGE_TERMS : -1;
    char server[300];
    server[0] = 0;
    if (which >= 0 || !strcmp(name, "host")) {
        if (pm_store_get("server", server, sizeof server) <= 0) strcpy(server, PM_DEFAULT_SERVER);
    }
    if (which >= 0) {
        char web[300], terms[300];
        if (pm_store_get("web", web, sizeof web) < 0) web[0] = 0;
        if (pm_store_get("terms", terms, sizeof terms) < 0) terms[0] = 0;
        return pm_page_address(which, server, web, terms, out, size);
    }
    if (!strcmp(name, "host")) {
        char host[260];
        int port, n;
        if (!pm_parse_server(server, host, sizeof host, &port)) return -1;
        n = (int)strlen(host);
        if (n >= size) return -1;
        strcpy(out, host);
        return n;
    }
    if (!strcmp(name, "detail") && size > 4) { strcpy(out, "high"); return 4; }
    return -1;
}

static int typing, typing_kind;
int pm_typing(void) { return typing; }
int pm_typing_secret(void) { return typing && typing_kind == 2; }

void pf_text_begin(const char *value, int kind, int max, const char *label, int x, int y, int w, int h) {
    (void)value; (void)max; (void)label; (void)x; (void)y; (void)w; (void)h;
    typing = 1;
    typing_kind = kind;
}
void pf_text_place(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void pf_text_end(void) { typing = 0; }

void pf_say(const char *text) { (void)text; }
void pf_label(const char *text) { (void)text; }
void pf_mirror(const char *items) { (void)items; }
void pf_fetch(int id, const char *path) { (void)id; (void)path; }
/* A link that cannot be opened shows the player nothing, and the events file says what happened. */
void pf_open_url(const char *url) {
    if (pm_open_url(url)) pm_trace("link", pm_open_url_by());
    else pm_trace("link", "not opened");
}
void pf_cred_open(int kind, const char *name, const char *label, const char *button) { (void)kind; (void)name; (void)label; (void)button; }
void pf_cred_place(int field, int x, int y, int w, int h) { (void)field; (void)x; (void)y; (void)w; (void)h; }
void pf_cred_close(void) { }
void pf_route_get(char *out, int size) { if (size > 0) out[0] = 0; }
void pf_route_set(const char *route, int replace) { (void)route; (void)replace; }
void pf_session_keep(const char *handle) { (void)handle; }
void pf_session_forget(void) { }
void pf_push_state(void) { }
void pf_push_on(const char *kinds) { (void)kinds; }
void pf_push_off(void) { }
void pf_push_kinds(const char *kinds) { (void)kinds; }

/* What this client says it is: the program, and the Mac with its system, such as "Power Macintosh G4, Mac OS 9.2.2". */
void pf_client(char *prog, int psize, char *mach, int msize) {
    long v = 0, machine = 0;
    char sys[24], model[40];
    Str255 name;
    snprintf(prog, (size_t)psize, "ParlorNet Play %s for Mac OS 9", PN_VERSION);
    sys[0] = 0;
    if (!Gestalt(gestaltSystemVersion, &v)) {
        if ((v & 0xF) == 0) snprintf(sys, sizeof sys, "Mac OS %ld.%ld", (v >> 8) & 0xF, (v >> 4) & 0xF);
        else snprintf(sys, sizeof sys, "Mac OS %ld.%ld.%ld", (v >> 8) & 0xF, (v >> 4) & 0xF, v & 0xF);
    }
    model[0] = 0;
    if (!Gestalt(gestaltMachineType, &machine) && machine > 0) {
        int i, n, k = 0;
        GetIndString(name, -16395, (short)machine);
        n = name[0];
        for (i = 1; i <= n && k < (int)sizeof model - 1; i++) if (name[i] >= 32 && name[i] < 127) model[k++] = (char)name[i];
        model[k] = 0;
    }
    if (model[0] && sys[0]) snprintf(mach, (size_t)msize, "%s, %s", model, sys);
    else snprintf(mach, (size_t)msize, "%s", sys[0] ? sys : model);
}
