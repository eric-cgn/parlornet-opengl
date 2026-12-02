/* Mac OS 9 platform: the opener that uses Internet Config. Internet Config is the system's record of the player's choices,
 * the default browser among them (the Internet control panel's Web page), and every Mac OS 9 has it in the Internet Config
 * Extension, in the Extensions folder. Its call ICLaunchURL does the whole job. It finds the program the player chose for
 * "http" and "https" (the preferences named Helper, a yen sign and the scheme), starts it when it is not running, and sends it the
 * Apple event that asks a browser to open an address: the event class 'GURL' and id 'GURL', with the address as the text of its
 * direct object. The program makes the call that way instead of building the event itself, since it would need Internet Config
 * to find the browser either way.
 *
 * The Retro68 image has no header for Internet Config. The program declares the six calls it uses and finds them in the
 * extension's code fragment when it first needs them, as gl.c does with OpenGL, so a Mac without the extension has no
 * links and the program starts as it did. The fragment's name is "ICAp;InternetConfigLib", which the extension's cfrg
 * resource says. */
#include <Multiverse.h>
#include <string.h>
#include "openurl.h"

typedef struct OpaqueICInstance *ic_inst;
enum { IC_READ_ONLY = 1 };                      /* icReadOnlyPerm */

static long (*ICStart_)(ic_inst *, unsigned long);
static long (*ICStop_)(ic_inst);
static long (*ICFindConfigFile_)(ic_inst, short, void *);
static long (*ICBegin_)(ic_inst, unsigned char);
static long (*ICEnd_)(ic_inst);
static long (*ICGetPref_)(ic_inst, const unsigned char *, long *, void *, long *);
static long (*ICLaunchURL_)(ic_inst, const unsigned char *, const void *, long, long *, long *);

static int looked, bound;

static int bind_call(ConnectionID lib, const char *name, void *slot) {
    Str255 p;
    Ptr where = 0;
    SymClass cls;
    size_t n = strlen(name);
    p[0] = (unsigned char)n;
    memcpy(p + 1, name, n);
    if (FindSymbol(lib, p, &where, &cls) || !where) return 0;
    *(void **)slot = where;
    return 1;
}

static int bind_ic(void) {
    ConnectionID lib;
    Ptr main_addr;
    Str255 err;
    if (looked) return bound;
    looked = 1;
    if (GetSharedLibrary("\pICAp;InternetConfigLib", kPowerPCArch, kReferenceCFrag, &lib, &main_addr, err)) return 0;
    bound = bind_call(lib, "ICStart", &ICStart_) && bind_call(lib, "ICStop", &ICStop_) &&
            bind_call(lib, "ICFindConfigFile", &ICFindConfigFile_) && bind_call(lib, "ICBegin", &ICBegin_) &&
            bind_call(lib, "ICEnd", &ICEnd_) && bind_call(lib, "ICGetPref", &ICGetPref_) &&
            bind_call(lib, "ICLaunchURL", &ICLaunchURL_);
    return bound;
}

/* a session with Internet Config, which the caller ends with ICStop */
static int start(ic_inst *inst) {
    *inst = 0;
    if (!bind_ic() || ICStart_(inst, 'PNPl') || !*inst) return 0;
    ICFindConfigFile_(*inst, 0, 0);              /* the default preferences; a failure shows when the preferences are read */
    return 1;
}

/* Whether the player has a default browser. The preferences named Helper, a yen sign and "http" or "https" hold the program
 * for that kind of address, as an ICAppSpec, which is a creator code and a name. Either one counts, and ICLaunchURL looks at the
 * one for the address it is given. Nothing is started. */
static int has_helper(ic_inst inst, const unsigned char *key) {
    unsigned char spec[96];
    long attr = 0, size = sizeof spec, creator;
    if (ICGetPref_(inst, key, &attr, spec, &size) || size < 4) return 0;
    creator = ((long)spec[0] << 24) | ((long)spec[1] << 16) | ((long)spec[2] << 8) | spec[3];
    return creator != 0 && creator != 0x3F3F3F3FL;
}

static int ic_found(void) {
    ic_inst inst;
    int ok = 0;
    if (!start(&inst)) return 0;
    if (!ICBegin_(inst, IC_READ_ONLY)) {
        ok = has_helper(inst, "\pHelper\245http") || has_helper(inst, "\pHelper\245https");
        ICEnd_(inst);
    }
    ICStop_(inst);
    return ok;
}

static int ic_open(const char *url) {
    ic_inst inst;
    long length = (long)strlen(url), first = 0, last = length;
    int ok = 0;
    if (!start(&inst)) return 0;
    if (!ICBegin_(inst, IC_READ_ONLY)) {
        ok = !ICLaunchURL_(inst, "\p", url, length, &first, &last);
        ICEnd_(inst);
    }
    ICStop_(inst);
    return ok;
}

const pm_opener pm_openers[] = {
    { "Internet Config", ic_found, ic_open }
};
const int pm_opener_count = (int)(sizeof pm_openers / sizeof pm_openers[0]);
