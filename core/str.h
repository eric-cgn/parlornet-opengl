/* ParlorNet Play's core: small string helpers. The core never prints, so text is put together here: copies that
 * always end in a NUL, numbers as text, a formatter that knows %s, %d and %c, and a reader that splits a protocol
 * line into its fields. */
#ifndef PN_STR_H
#define PN_STR_H

/* Copies s into d (size bytes with the NUL), cutting it if it is longer. */
void s_cpy(char *d, const char *s, int size);
/* Adds s to the end of d. */
void s_cat(char *d, const char *s, int size);
void s_cati(char *d, long n, int size);
/* d is fmt with each %s, %d (an int) and %c filled in; %% is a percent sign. Returns the length. */
int s_fmt(char *d, int size, const char *fmt, ...);
int s_eq(const char *a, const char *b);
int s_ieq(const char *a, const char *b);         /* the same, letters in any case */
int s_starts(const char *s, const char *prefix);
long s_num(const char *s);                       /* the number at the start of s, or 0 */
int s_isnum(const char *s);                      /* s is digits only, at least one */
char s_lower(char c);
char s_upper(char c);

/* A line split into fields at each TAB: w[i] point into buf, which holds a copy of the line. A field holds
 * spaces as they are. */
#define S_WORDS 96
typedef struct {
    char buf[200];
    const char *w[S_WORDS];
    int n;
} s_words;
void s_split(s_words *out, const char *line);
/* A text split into words at single spaces, for the words inside one field. */
void s_split_sp(s_words *out, const char *text);
/* the fields from i on, joined with spaces */
void s_rest(const s_words *ws, int i, char *out, int size);
/* the word i, or "" past the end */
const char *s_word(const s_words *ws, int i);

#endif
