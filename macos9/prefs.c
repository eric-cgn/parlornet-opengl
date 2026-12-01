/* Mac OS 9 platform: the preferences file, "ParlorNet Play Preferences" in the Preferences folder of the System Folder.
 * The text of it is pm_store_encode's (logic.h). */
#include <Multiverse.h>
#include "../core/platform.h"
#include "mac.h"

#define PREFS_MAX 32768
#define SYSTEM_DISK -32768

static int spec_of(FSSpec *spec, int create_folder) {
    short vref;
    long dir;
    if (FindFolder(SYSTEM_DISK, kPreferencesFolderType, create_folder, &vref, &dir)) return 0;
    FSMakeFSSpec(vref, dir, "\pParlorNet Play Preferences", spec);     /* fnfErr for a file not made yet still fills in the spec */
    return 1;
}

void pm_prefs_load(void) {
    FSSpec spec;
    short ref;
    long n = 0, size = 0;
    char *data;
    if (!spec_of(&spec, 0)) return;
    if (FSpOpenDF(&spec, fsRdPerm, &ref)) return;
    GetEOF(ref, &size);
    if (size > 0 && size <= PREFS_MAX && (data = (char *)NewPtr(size)) != 0) {
        n = size;
        if (!FSRead(ref, &n, data)) pm_store_decode(data, n);
        DisposePtr(data);
    }
    FSClose(ref);
}

void pm_prefs_save(void) {
    FSSpec spec;
    short ref;
    long n;
    char *data = (char *)NewPtr(PREFS_MAX);
    if (!data) return;
    n = pm_store_encode(data, PREFS_MAX);
    if (n >= 0 && spec_of(&spec, 1)) {
        OSErr e = FSpOpenDF(&spec, fsRdWrPerm, &ref);
        if (e == fnfErr) {
            if (FSpCreate(&spec, 'PNPl', 'pref', smSystemScript) == noErr) e = FSpOpenDF(&spec, fsRdWrPerm, &ref);
        }
        if (e == noErr) {
            long w = n;
            SetEOF(ref, 0);
            FSWrite(ref, &w, data);
            SetEOF(ref, n);
            FSClose(ref);
        }
    }
    DisposePtr(data);
}

int pf_store_get(const char *key, char *out, int size) { return pm_store_get(key, out, size); }

void pf_store_set(const char *key, const char *value) {
    if (pm_store_set(key, value)) pm_prefs_save();
}
