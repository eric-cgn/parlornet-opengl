/* Mac OS 9 platform: the Mac Roman character set, which QuickDraw's text is in. See logic.h. */
#include "logic.h"

/* Mac Roman 0x80 to 0xFF as Unicode. */
static const unsigned short HIGH[128] = {
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1,
    0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,
    0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3,
    0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,
    0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF,
    0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,
    0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211,
    0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,
    0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB,
    0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,
    0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA,
    0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
    0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1,
    0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
    0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC,
    0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
};

int pm_macroman(unsigned code) {
    int i;
    if (code < 0x80) return (int)code;
    for (i = 0; i < 128; i++) if (HIGH[i] == code) return 0x80 + i;
    return -1;
}

unsigned pm_unicode(unsigned char mac) {
    return mac < 0x80 ? mac : HIGH[mac - 0x80];
}

/* The shapes that the glyph code draws by hand for characters that Mac Roman lacks: the advance of each, in 64ths of the
 * size, or 0 for a character that has no shape. */
int pm_shape_advance(unsigned code) {
    switch (code) {
    case 0x00D7: case 0x2212: return 38;                              /* the multiplication sign and the minus sign */
    case 0x2713: return 46;                                            /* the check mark */
    case 0x25B6: case 0x25C0: case 0x25BC: case 0x25B2: return 42;     /* the triangles */
    case 0x2605: return 54;                                            /* the star */
    default: return 0;
    }
}

/* What stands in for a character that Mac Roman lacks, in plain ASCII. */
static const struct { unsigned code; const char *text; } PLAIN[] = {
    {0x00D7, "x"}, {0x2212, "-"}, {0x2010, "-"}, {0x2011, "-"}, {0x2012, "-"}, {0x2015, "-"}, {0x2713, "*"}, {0x2714, "*"},
    {0x2605, "*"}, {0x2606, "*"}, {0x25B6, ">"}, {0x25C0, "<"}, {0x25BC, "v"}, {0x25B2, "^"}, {0x2190, "<-"}, {0x2192, "->"},
    {0x2191, "^"}, {0x2193, "v"}, {0x00D0, "D"}, {0x00DD, "Y"}, {0x00DE, "Th"}, {0x00F0, "d"}, {0x00FD, "y"}, {0x00FE, "th"},
    {0x00FF, "y"}, {0x00B2, "2"}, {0x00B3, "3"}, {0x00B9, "1"}, {0x00BC, "1/4"}, {0x00BD, "1/2"}, {0x00BE, "3/4"},
    {0x2024, "."}, {0x2032, "'"}, {0x2033, "\""}, {0x02BC, "'"}, {0x00AD, ""}, {0x200B, ""}, {0x200C, ""}, {0x200D, ""},
    {0xFEFF, ""}, {0x2009, " "}, {0x2002, " "}, {0x2003, " "}, {0x2007, " "}, {0x202F, " "}, {0x20AC, "EUR"}, {0x2116, "No."},
    {0x2212, "-"}, {0x2260, "!="}, {0x2264, "<="}, {0x2265, ">="}, {0, 0}
};
static const char LATIN_A[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";

/* The code of the character that starts at in, and how many bytes it takes. A byte that does not start a whole, valid
 * sequence is one byte of its own and 0xFFFD. */
static unsigned utf8_next(const unsigned char *in, int *len) {
    unsigned c = in[0], code;
    int n, i;
    *len = 1;
    if (c < 0x80) return c;
    if (c >= 0xC2 && c < 0xE0) { n = 2; code = c & 0x1F; }
    else if (c >= 0xE0 && c < 0xF0) { n = 3; code = c & 0x0F; }
    else if (c >= 0xF0 && c < 0xF5) { n = 4; code = c & 0x07; }
    else return 0xFFFD;
    for (i = 1; i < n; i++) {
        if ((in[i] & 0xC0) != 0x80) return 0xFFFD;
        code = (code << 6) | (in[i] & 0x3F);
    }
    if ((n == 3 && code < 0x800) || (n == 4 && (code < 0x10000 || code > 0x10FFFF)) || (code >= 0xD800 && code < 0xE000)) return 0xFFFD;
    *len = n;
    return code;
}

int pm_utf8_to_macroman(const char *in, char *out, int size) {
    int o = 0;
    const unsigned char *p = (const unsigned char *)in;
    if (size < 1) return 0;
    while (*p && o < size - 1) {
        int len, mac;
        unsigned code = utf8_next(p, &len);
        const char *rep = 0;
        p += len;
        if (code == 0xFFFD) { out[o++] = '?'; continue; }          /* not a character at all */
        mac = pm_macroman(code);
        if (mac >= 0) { out[o++] = (char)mac; continue; }
        if (code >= 0x100 && code < 0x180) { out[o++] = LATIN_A[code - 0x100]; continue; }
        if (code >= 0x300 && code < 0x370) continue;                  /* an accent on its own is left out */
        {
            int i;
            for (i = 0; PLAIN[i].text; i++) if (PLAIN[i].code == code) { rep = PLAIN[i].text; break; }
        }
        if (!rep) rep = "?";
        while (*rep && o < size - 1) out[o++] = *rep++;
    }
    out[o] = 0;
    return o;
}
