/* ParlorNet Play's core: reading the server's lists. See lists.h. */
#include <string.h>
#include "str.h"
#include "lists.h"

int lst_parse_table(const char *line, lst_table *t) {
    s_words w;
    int i, k;
    const char *p;
    s_split(&w, line);
    memset(t, 0, sizeof *t);
    if (!s_eq(s_word(&w, 0), "TABLE") || w.n < 7) return 0;
    s_cpy(t->id, w.w[1], sizeof t->id); s_cpy(t->key, w.w[2], sizeof t->key); s_cpy(t->rules, w.w[3], sizeof t->rules);
    t->filled = (int)s_num(w.w[4]);
    p = strchr(w.w[4], '/');
    t->seats = p ? (int)s_num(p + 1) : 2;
    if (t->seats > LST_SEATS) t->seats = LST_SEATS;
    s_cpy(t->status, w.w[5], sizeof t->status);
    /* the seated, by commas */
    p = w.w[6];
    for (k = 0; k < LST_SEATS && *p; k++) {
        int n = 0;
        while (p[n] && p[n] != ',') n++;
        if (n > 15) n = 15;
        memcpy(t->seated[k], p, (size_t)n); t->seated[k][n] = 0;
        p += n;
        if (*p == ',') p++;
    }
    for (; k < t->seats; k++) s_cpy(t->seated[k], "-", 16);
    t->pub = 1;
    for (i = 7; i < w.n; i++) {
        if (s_starts(w.w[i], "vis=")) t->pub = !s_eq(w.w[i] + 4, "private");
        else if (s_starts(w.w[i], "turn=")) t->turn = (int)s_num(w.w[i] + 5);
        else if (s_starts(w.w[i], "bot=")) {
            const char *b = w.w[i] + 4;
            while (*b) {
                int seat = (int)s_num(b);
                if (seat >= 0 && seat < LST_SEATS && !t->bot[seat]) { t->bot[seat] = 1; t->nbots++; }
                while (*b && *b != ',') b++;
                if (*b) b++;
            }
        }
    }
    return 1;
}

int lst_client(const char *line, char *text, int size) {
    s_words w;
    int seat, n;
    s_split(&w, line);
    if (!s_eq(s_word(&w, 0), "CLIENT") || !s_isnum(s_word(&w, 1))) return -1;
    seat = (int)s_num(w.w[1]);
    s_cpy(text, s_word(&w, 2), size);
    n = (int)strlen(text);
    while (n && text[n - 1] == ' ') text[--n] = 0;
    return n ? seat : -1;
}

int lst_parse_tables(const pn_reply *r, lst_table *out, int max, int *more) {
    int i, n = 0;
    if (more) *more = 0;
    for (i = 0; i < r->n; i++) {
        const char *l = r->lines[i];
        char text[80];
        int seat;
        if (pn_is(l, "TABLE")) { if (n < max && lst_parse_table(l, &out[n])) n++; }
        else if (n && (seat = lst_client(l, text, sizeof text)) >= 0 && seat < LST_SEATS) s_cpy(out[n - 1].client[seat], text, 80);
    }
    if (more && pn_is(r->final, "MORE")) { char m[16]; pn_field(r->final, 1, m, sizeof m); *more = (int)s_num(m); }
    return n;
}

/* The TURN events of a reply (FEED, or EVENTS with kinds=TURN): EVENT table seq TURN seat name stamp count, then
 * count lines that say MOVE, PROG or MACH. The reply names no game. */
int lst_parse_turns(const pn_reply *r, lst_turn *out, int max) {
    int i, n = 0;
    for (i = 0; i < r->n; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (s_eq(s_word(&w, 0), "EVENT") && s_eq(s_word(&w, 3), "TURN") && w.n >= 8) {
            int body = (int)s_num(w.w[7]), k;
            lst_turn *t = 0;
            if (n < max) {
                t = &out[n++];
                memset(t, 0, sizeof *t);
                s_cpy(t->tid, w.w[1], sizeof t->tid); t->seq = s_num(w.w[2]); s_cpy(t->at, w.w[6], sizeof t->at);
                t->seat = (int)s_num(w.w[4]); s_cpy(t->name, w.w[5], sizeof t->name);
            }
            for (k = 0; k < body && i + 1 < r->n; k++) {
                s_words b;
                i++;
                if (!t) continue;
                s_split(&b, r->lines[i]);
                if (b.n < 2) continue;
                if (s_eq(b.w[0], "MOVE")) s_cpy(t->move, b.w[1], sizeof t->move);
                else if (s_eq(b.w[0], "PROG")) s_cpy(t->prog, b.w[1], sizeof t->prog);
                else if (s_eq(b.w[0], "MACH")) s_cpy(t->mach, b.w[1], sizeof t->mach);
            }
        }
    }
    return n;
}

static int score_of(const s_words *w, int at, lst_score *s) {
    int k, v[5];
    for (k = 0; k < 5; k++) { if (!s_isnum(s_word(w, at + k))) return 0; v[k] = (int)s_num(w->w[at + k]); }
    s->points = v[0]; s->wins = v[1]; s->draws = v[2]; s->losses = v[3]; s->resigns = v[4];
    s->rank = s_isnum(s_word(w, at + 5)) ? (int)s_num(w->w[at + 5]) : 0;
    return 1;
}

int lst_parse_top(const pn_reply *r, lst_score *out, int max) {
    int i, n = 0;
    for (i = 0; i < r->n && n < max; i++) {
        s_words w;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "RANK") || w.n < 8 || !s_isnum(w.w[1])) continue;
        if (!score_of(&w, 3, &out[n])) continue;
        out[n].rank = (int)s_num(w.w[1]);
        s_cpy(out[n].name, w.w[2], sizeof out[n].name);
        n++;
    }
    return n;
}

void lst_parse_profile(const pn_reply *r, lst_profile *p) {
    int i;
    memset(p, 0, sizeof *p);
    for (i = 0; i < r->n; i++) {
        s_words w;
        const char *k;
        s_split(&w, r->lines[i]);
        if (!s_eq(s_word(&w, 0), "PROFILE") || w.n < 3) continue;
        k = w.w[1];
        if (s_eq(k, "NAME")) s_cpy(p->name, w.w[2], sizeof p->name);
        else if (s_eq(k, "SCORE") && w.n >= 7) p->has_score = score_of(&w, 2, &p->score);
        else if (s_eq(k, "PREFERRED")) s_cpy(p->pref, w.w[2], sizeof p->pref);
        else if (s_eq(k, "GAME") && w.n >= 4 && p->ngames < LST_COUNTS) {
            s_cpy(p->games[p->ngames].text, w.w[2], sizeof p->games[0].text);
            p->games[p->ngames++].n = (int)s_num(w.w[3]);
        } else if ((s_eq(k, "PROGRAM") || s_eq(k, "MACHINE")) && w.n >= 4) {
            int prog = s_eq(k, "PROGRAM");
            lst_count *c = prog ? p->progs : p->machs;
            int *n = prog ? &p->nprogs : &p->nmachs;
            if (*n >= LST_COUNTS) continue;
            c[*n].n = (int)s_num(w.w[2]);
            s_cpy(c[*n].text, w.w[3], sizeof c[0].text);
            (*n)++;
        }
    }
}

static int starts_ci(const char *s, const char *p) {
    while (*p) if (s_lower(*s++) != s_lower(*p++)) return 0;
    return 1;
}

void lst_via(const char *prog, const char *mach, char *out, int size) {
    static const char *SYS[] = {"macOS", "Mac OS", "MacOS", "OS X", "Windows", "Linux", "Android", "ChromeOS", "Chrome OS",
                                "iOS", "iPadOS", "Unix", "SunOS", "OS/2", "BeOS", 0};
    int i, sys = 0;
    out[0] = 0;
    if (prog && prog[0]) {
        s_cat(out, "with ", size);
        if (s_starts(prog, "Outland Gateway") || s_starts(prog, "ParlorNet bot")) s_cat(out, "the ", size);
        s_cat(out, prog, size);
    }
    if (mach && mach[0]) {
        for (i = 0; SYS[i]; i++) {
            int n = (int)strlen(SYS[i]);
            char after = mach[n];
            if (starts_ci(mach, SYS[i]) && !((after >= 'a' && after <= 'z') || (after >= 'A' && after <= 'Z') || (after >= '0' && after <= '9') || after == '_')) { sys = 1; break; }
        }
        if (out[0]) s_cat(out, " ", size);
        s_cat(out, "on ", size);
        if (!sys) s_cat(out, strchr("AEIOU", mach[0]) || (mach[0] == 'i' && mach[1] >= 'A' && mach[1] <= 'Z') ? "an " : "a ", size);
        s_cat(out, mach, size);
    }
}
