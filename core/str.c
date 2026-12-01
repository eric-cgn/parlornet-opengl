/* ParlorNet Play's core: small string helpers. See str.h. */
#include <stdarg.h>
#include <string.h>
#include "str.h"

void s_cpy(char *d, const char *s, int size) {
    int i = 0;
    if (size <= 0) return;
    if (s) while (s[i] && i < size - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

void s_cat(char *d, const char *s, int size) {
    int n = (int)strlen(d);
    if (n < size) s_cpy(d + n, s, size - n);
}

static void num_text(char *out, long n) {
    char t[24];
    int k = 0, o = 0;
    unsigned long u = n < 0 ? (unsigned long)(-(n + 1)) + 1 : (unsigned long)n;
    if (n < 0) out[o++] = '-';
    do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (k) out[o++] = t[--k];
    out[o] = 0;
}

void s_cati(char *d, long n, int size) {
    char t[24];
    num_text(t, n);
    s_cat(d, t, size);
}

int s_fmt(char *d, int size, const char *fmt, ...) {
    va_list ap;
    int o = 0;
    if (size <= 0) return 0;
    va_start(ap, fmt);
    while (*fmt && o < size - 1) {
        char t[24];
        const char *add = 0;
        if (*fmt != '%') { d[o++] = *fmt++; continue; }
        fmt++;
        if (*fmt == 's') { add = va_arg(ap, const char *); if (!add) add = ""; }
        else if (*fmt == 'd') { num_text(t, va_arg(ap, int)); add = t; }
        else if (*fmt == 'c') { t[0] = (char)va_arg(ap, int); t[1] = 0; add = t; }
        else if (*fmt == '%') add = "%";
        if (*fmt) fmt++;
        while (add && *add && o < size - 1) d[o++] = *add++;
    }
    d[o] = 0;
    va_end(ap);
    return o;
}

int s_eq(const char *a, const char *b) { return strcmp(a, b) == 0; }
char s_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
char s_upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
int s_ieq(const char *a, const char *b) {
    while (*a && *b && s_lower(*a) == s_lower(*b)) { a++; b++; }
    return !*a && !*b;
}
int s_starts(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }

long s_num(const char *s) {
    long n = 0;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
    return neg ? -n : n;
}

int s_isnum(const char *s) {
    if (!*s) return 0;
    while (*s) { if (*s < '0' || *s > '9') return 0; s++; }
    return 1;
}

static void split_at(s_words *out, const char *line, char sep) {
    char *p = out->buf;
    s_cpy(out->buf, line, sizeof out->buf);
    out->n = 0;
    if (!*p) return;
    while (out->n < S_WORDS) {
        out->w[out->n++] = p;
        while (*p && *p != sep) p++;
        if (!*p) break;
        *p++ = 0;
    }
}
void s_split(s_words *out, const char *line) { split_at(out, line, '\t'); }
void s_split_sp(s_words *out, const char *text) {
    int i, k = 0;
    split_at(out, text, ' ');
    /* a run of spaces is one gap, as the words of a sentence are read */
    for (i = 0; i < out->n; i++) if (out->w[i][0]) out->w[k++] = out->w[i];
    out->n = k;
}

const char *s_word(const s_words *ws, int i) { return i >= 0 && i < ws->n ? ws->w[i] : ""; }

void s_rest(const s_words *ws, int i, char *out, int size) {
    out[0] = 0;
    for (; i < ws->n; i++) {
        if (out[0]) s_cat(out, " ", size);
        s_cat(out, ws->w[i], size);
    }
}
