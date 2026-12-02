/* Mac OS 9 platform: opening a link, apart from the system. See openurl.h. */
#include <string.h>
#include "logic.h"
#include "openurl.h"

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int starts_nocase(const char *s, const char *prefix) {
    while (*prefix) if (lower((unsigned char)*s++) != *prefix++) return 0;
    return 1;
}

int pm_url_ok(const char *url) {
    int n, at;
    if (!url) return 0;
    if (starts_nocase(url, "http://")) at = 7;
    else if (starts_nocase(url, "https://")) at = 8;
    else return 0;
    for (n = 0; url[n]; n++) {
        unsigned char c = (unsigned char)url[n];
        if (n >= PM_URL_MAX || c <= 32 || c >= 127) return 0;
    }
    return n > at && url[at] != '/';
}

static int ready = -1;                             /* -1 not asked yet */
static const char *used = "";

void pm_open_url_reset(void) { ready = -1; used = ""; }

int pm_open_url_ready(void) {
    int i;
    if (ready < 0) {
        ready = 0;
        for (i = 0; i < pm_opener_count; i++) if (pm_openers[i].found()) { ready = 1; break; }
    }
    return ready;
}

int pm_open_url(const char *url) {
    int i;
    used = "";
    if (!pm_url_ok(url) || !pm_open_url_ready()) return 0;
    for (i = 0; i < pm_opener_count; i++) {
        if (!pm_openers[i].found()) continue;
        if (pm_openers[i].open(url)) { used = pm_openers[i].name; return 1; }
    }
    return 0;
}

const char *pm_open_url_by(void) { return used; }

/* the address, with a slash at the end, as the pages' names follow it */
static int with_slash(const char *base, char *out, int size) {
    int n = (int)strlen(base);
    if (!pm_url_ok(base)) return -1;
    if (base[n - 1] != '/') n++;
    if (n >= size) return -1;
    strcpy(out, base);
    out[n - 1] = '/';
    out[n] = 0;
    return n;
}

static int is_public_parlor(const char *server) {
    char host[260];
    int port = 0, i;
    if (!server || !pm_parse_server(server, host, sizeof host, &port) || port != PM_PORT) return 0;
    for (i = 0; host[i] || PM_DEFAULT_SERVER[i]; i++) if (lower((unsigned char)host[i]) != PM_DEFAULT_SERVER[i]) return 0;
    return 1;
}

int pm_page_address(int which, const char *server, const char *web, const char *terms, char *out, int size) {
    int n;
    if (which == PM_PAGE_TERMS) {
        if (terms && terms[0]) {
            if (!pm_url_ok(terms) || (int)strlen(terms) >= size) return -1;
            strcpy(out, terms);
            return (int)strlen(out);
        }
        if (!(web && web[0]) && is_public_parlor(server)) {
            n = with_slash(PM_DEFAULT_WEB, out, size - 9);
            if (n < 0) return -1;
            strcpy(out + n, "terms.htm");
            return n + 9;
        }
        return -1;
    }
    if (web && web[0]) return with_slash(web, out, size);
    if (is_public_parlor(server)) return with_slash(PM_DEFAULT_WEB, out, size);
    return -1;
}
