/* Mac OS 9 platform: opening a link in the player's browser. This part needs no Toolbox, so the tests build it on any machine.
 * The openers (openic.c) are the part that calls the system. */
#ifndef PM_OPENURL_H
#define PM_OPENURL_H

/* The longest address the program opens. The core's own addresses are much shorter. */
#define PM_URL_MAX 1024

/* 1 when the address is one the program may open: it starts with http:// or https:// (in either case), has something after
 * that, is at most PM_URL_MAX characters, and every character is printable ASCII with no space. Nothing else is opened. */
int pm_url_ok(const char *url);

/* One way of opening a link. found says whether it can work on this Mac, without starting anything. open tries the link
 * and answers 1 when the system took it. */
typedef struct pm_opener {
    const char *name;
    int (*found)(void);
    int (*open)(const char *url);
} pm_opener;

/* The openers, in the order they are tried. openic.c has them. */
extern const pm_opener pm_openers[];
extern const int pm_opener_count;

/* 1 when an opener has found a way to open links. It is asked once, the first time, and the answer is kept. */
int pm_open_url_ready(void);
/* Opens a link with the first opener that found a way and takes it. 1 on success. A link that pm_url_ok refuses, and a link
 * that no opener takes, give 0. */
int pm_open_url(const char *url);
/* The name of the opener that took the last link, or "" when the last one failed. */
const char *pm_open_url_by(void);
void pm_open_url_reset(void);                       /* forgets the kept answer (for the tests) */

/* The addresses of the parlor's pages, for pf_param("classic") and pf_param("terms"). server is the address the program
 * connects to, as typed. web is the web site's address and terms the address of its terms page, from the preferences, or 0.
 * The web site's address ends in a slash and a pages name follows it ("welcome.htm"). Without a web address of its own, the
 * public parlor (PM_DEFAULT_SERVER) has PM_DEFAULT_WEB and its terms page. Another parlor has no address for a page until the
 * preferences give one. The answer is the length, or -1 when there is none or it does not fit in size bytes. */
#define PM_DEFAULT_WEB "https://parlornet.org/"
#define PM_PAGE_CLASSIC 0
#define PM_PAGE_TERMS 1
int pm_page_address(int which, const char *server, const char *web, const char *terms, char *out, int size);

#endif
