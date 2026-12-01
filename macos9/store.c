/* Mac OS 9 platform: the preferences, a few short values by name, kept in memory and written to a text file with a line
 * for each, "name=value". A backslash and a line break in a value are written as \\ and \n. See logic.h. */
#include <stdlib.h>
#include <string.h>
#include "logic.h"

#define MAXKEYS 64
#define KEYLEN 40
#define VALLEN 1024

static char keys[MAXKEYS][KEYLEN];
static char *vals[MAXKEYS];
static int nkeys;

static int find(const char *key) {
    int i;
    for (i = 0; i < nkeys; i++) if (!strcmp(keys[i], key)) return i;
    return -1;
}

static void drop(int i) {
    free(vals[i]);
    nkeys--;
    if (i < nkeys) { memcpy(keys[i], keys[nkeys], KEYLEN); vals[i] = vals[nkeys]; }
    vals[nkeys] = 0;
}

void pm_store_clear(void) {
    while (nkeys) drop(nkeys - 1);
}

int pm_store_get(const char *key, char *out, int size) {
    int i = find(key), n;
    if (i < 0 || size < 1) return -1;
    n = (int)strlen(vals[i]);
    if (n > size - 1) n = size - 1;
    memcpy(out, vals[i], (size_t)n);
    out[n] = 0;
    return n;
}

int pm_store_set(const char *key, const char *value) {
    int i = find(key);
    size_t n;
    char *copy;
    if (!value) {
        if (i < 0) return 0;
        drop(i);
        return 1;
    }
    if (strlen(key) >= KEYLEN || !key[0]) return 0;
    n = strlen(value);
    if (n >= VALLEN) n = VALLEN - 1;
    if (i >= 0 && strlen(vals[i]) == n && !memcmp(vals[i], value, n)) return 0;
    if (i < 0 && nkeys == MAXKEYS) return 0;
    copy = (char *)malloc(n + 1);
    if (!copy) return 0;
    memcpy(copy, value, n);
    copy[n] = 0;
    if (i < 0) { i = nkeys++; strcpy(keys[i], key); }
    else free(vals[i]);
    vals[i] = copy;
    return 1;
}

static long put(char *out, long max, long at, char c) {
    if (at >= max) return -1;
    out[at] = c;
    return at + 1;
}

long pm_store_encode(char *out, long max) {
    long at = 0;
    int i;
    const char *p;
    for (i = 0; i < nkeys && at >= 0; i++) {
        for (p = keys[i]; *p && at >= 0; p++) at = put(out, max, at, *p);
        at = at < 0 ? at : put(out, max, at, '=');
        for (p = vals[i]; *p && at >= 0; p++) {
            if (*p == '\\') { at = put(out, max, at, '\\'); at = at < 0 ? at : put(out, max, at, '\\'); }
            else if (*p == '\n' || *p == '\r') { at = put(out, max, at, '\\'); at = at < 0 ? at : put(out, max, at, 'n'); }
            else at = put(out, max, at, *p);
        }
        at = at < 0 ? at : put(out, max, at, '\n');
    }
    return at;
}

void pm_store_decode(const char *data, long n) {
    long i = 0;
    pm_store_clear();
    while (i < n) {
        char key[KEYLEN], val[VALLEN];
        int k = 0, v = 0;
        while (i < n && data[i] != '=' && data[i] != '\n' && data[i] != '\r') { if (k < KEYLEN - 1) key[k++] = data[i]; i++; }
        key[k] = 0;
        if (i < n && data[i] == '=') {
            i++;
            while (i < n && data[i] != '\n' && data[i] != '\r') {
                char c = data[i++];
                if (c == '\\' && i < n) { c = data[i++]; if (c == 'n') c = '\n'; }
                if (v < VALLEN - 1) val[v++] = c;
            }
            val[v] = 0;
            if (k) pm_store_set(key, val);
        }
        while (i < n && data[i] != '\n') i++;
        i++;
    }
}
