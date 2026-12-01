/* Mac OS 9 platform: the glyphs, drawn with QuickDraw. Each size and weight of text is drawn once, into an offscreen
 * 1-bit GWorld at two to four times the size asked for, and each pixel of the result is the share of the larger
 * pixels under it that are black. That gives the coverage image the core wants, with smooth edges, whether or not the
 * system smooths its fonts. The faces are Helvetica, Times and Courier, which Mac OS 9 has as TrueType. A character
 * that Mac Roman lacks is drawn by hand. */
#include <Multiverse.h>
#include <string.h>
#include "../core/platform.h"
#include "mac.h"

#define MAXS 4

static const unsigned char ONES[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};

static short font_of(int face) {
    static short fonts[3];
    static int known[3];
    if (face < 0 || face > 2) face = 0;
    if (!known[face]) {
        short n = 0;
        Str255 name;
        const char *w = face == PF_SERIF ? "Times" : face == PF_MONO ? "Courier" : "Helvetica";
        name[0] = (unsigned char)strlen(w);
        memcpy(name + 1, w, name[0]);
        GetFNum(name, &n);
        fonts[face] = n;
        known[face] = 1;
    }
    return fonts[face];
}

/* the shape drawn for a character that Mac Roman has no code for: its advance in 64ths of the size, and a way to draw it */
static int shape_advance(unsigned code) {
    switch (code) {
    case 0x00D7: case 0x2212: return 38;                              /* the multiplication sign and the minus sign */
    case 0x2713: return 46;                                            /* the check mark */
    case 0x25B6: case 0x25C0: case 0x25BC: case 0x25B2: return 42;     /* the triangles */
    case 0x2605: return 54;                                            /* the star */
    default: return 0;
    }
}

/* draws the shape with its left edge at x and its baseline at y, at size s in the GWorld's own pixels */
static void draw_shape(unsigned code, int x, int y, int s) {
    PolyHandle p;
    int t = s * 7 / 100 + 1;
    int mid = y - s * 36 / 100, r = s * 26 / 100, left = x + s * 5 / 100;
    switch (code) {
    case 0x00D7:
        PenSize(t, t);
        MoveTo(left, mid - r * 8 / 10); LineTo(left + r * 16 / 10, mid + r * 8 / 10);
        MoveTo(left, mid + r * 8 / 10); LineTo(left + r * 16 / 10, mid - r * 8 / 10);
        break;
    case 0x2212:
        PenSize(t, t);
        MoveTo(left, mid); LineTo(left + r * 16 / 10, mid);
        break;
    case 0x2713:
        PenSize(t + 1, t + 1);
        MoveTo(left, mid + r * 2 / 10); LineTo(left + r * 5 / 10, mid + r * 9 / 10); LineTo(left + r * 20 / 10, mid - r * 11 / 10);
        break;
    case 0x25B6: case 0x25C0: case 0x25BC: case 0x25B2: {
        int a = r * 11 / 10;
        p = OpenPoly();
        if (code == 0x25B6) { MoveTo(left + s * 4 / 100, mid - a); LineTo(left + s * 4 / 100 + a * 17 / 10, mid); LineTo(left + s * 4 / 100, mid + a); }
        else if (code == 0x25C0) { MoveTo(left + s * 4 / 100 + a * 17 / 10, mid - a); LineTo(left + s * 4 / 100, mid); LineTo(left + s * 4 / 100 + a * 17 / 10, mid + a); }
        else if (code == 0x25BC) { MoveTo(left, mid - a * 7 / 10); LineTo(left + a * 20 / 10, mid - a * 7 / 10); LineTo(left + a, mid + a * 9 / 10); }
        else { MoveTo(left, mid + a * 7 / 10); LineTo(left + a * 20 / 10, mid + a * 7 / 10); LineTo(left + a, mid - a * 9 / 10); }
        ClosePoly();
        PaintPoly(p);
        KillPoly(p);
        break;
    }
    case 0x2605: {
        static const short px10[10] = {0, 3, 10, 4, 6, 0, -6, -4, -10, -3};
        static const short py10[10] = {-10, -3, -3, 1, 9, 5, 9, 1, -3, -3};
        int i, cx = left + r * 15 / 10, cy = mid, k = r * 13 / 10;
        p = OpenPoly();
        MoveTo(cx + px10[0] * k / 10, cy + py10[0] * k / 10);
        for (i = 1; i < 10; i++) LineTo(cx + px10[i] * k / 10, cy + py10[i] * k / 10);
        LineTo(cx + px10[0] * k / 10, cy + py10[0] * k / 10);
        ClosePoly();
        PaintPoly(p);
        KillPoly(p);
        break;
    }
    default: break;
    }
    PenNormal();
}

int pf_glyphs(int px, int face, int weight, const unsigned *codes, int count, unsigned char *mask, int w, int max_h,
              int cell_h, int *gx, int *gy, int *gcw, int *adv64) {
    int S = px <= 24 ? 4 : px <= 48 ? 3 : 2;
    int i, X = 0, Y = 0, rows_start, last_row_end;
    GWorldPtr gw = 0;
    CGrafPtr save_port;
    GDHandle save_dev;
    PixMapHandle pm;
    Rect r;
    int cellS = cell_h * S, sizeS = px * S;
    /* measure: the advance of each character at the larger size, and where the cells go */
    GetGWorld(&save_port, &save_dev);
    SetRect(&r, 0, 0, w * S + 16, cellS);     /* a few pixels more than the row, so that reading a pixel never reaches past it */
    if (NewGWorld(&gw, 1, &r, 0, 0, 0)) return -1;
    SetGWorld(gw, 0);
    TextFont(font_of(face));
    TextSize(sizeS);
    TextFace(weight >= 600 ? bold : normal);
    TextMode(srcOr);
    SetFractEnable(true);
    for (i = 0; i < count; i++) {
        int mc = pm_macroman(codes[i]), wS;
        if (mc >= 0) wS = CharWidth((CharParameter)mc) * 64 / S;
        else wS = shape_advance(codes[i]) * px;
        if (mc >= 0 && mc < 32) wS = 0;
        adv64[i] = wS;
        gcw[i] = (wS + 63) / 64 + 4;
        if (X + gcw[i] > w) { X = 0; Y += cell_h; }
        if (Y + cell_h > max_h) { SetGWorld(save_port, save_dev); DisposeGWorld(gw); return -1; }
        gx[i] = X; gy[i] = Y;
        X += gcw[i];
    }
    last_row_end = Y + cell_h;
    pm = GetGWorldPixMap(gw);
    LockPixels(pm);
    /* draw a row of cells at a time and read it back */
    for (rows_start = 0; rows_start < last_row_end; rows_start += cell_h) {
        const unsigned char *base;
        long rb;
        int first = -1;
        for (i = 0; i < count; i++) if (gy[i] == rows_start) { first = i; break; }
        if (first < 0) continue;
        EraseRect(&r);
        for (i = first; i < count && gy[i] == rows_start; i++) {
            int mc = pm_macroman(codes[i]);
            int penx = (gx[i] + 2) * S, base_y = (cell_h / 2) * S + sizeS * 36 / 100;
            if (mc >= 32) { MoveTo(penx, base_y); DrawChar((CharParameter)mc); }
            else if (mc < 0) draw_shape(codes[i], penx, base_y, sizeS);
        }
        base = (const unsigned char *)GetPixBaseAddr(pm);
        rb = (*pm)->rowBytes & 0x3FFF;
        for (i = first; i < count && gy[i] == rows_start; i++) {
            int oy, ox;
            for (oy = 0; oy < cell_h; oy++) {
                for (ox = 0; ox < gcw[i]; ox++) {
                    int sy, bit = (gx[i] + ox) * S, sum = 0;
                    for (sy = 0; sy < S; sy++) {
                        const unsigned char *row = base + (long)(oy * S + sy) * rb;
                        int v = (row[bit >> 3] << 8) | row[(bit >> 3) + 1];
                        v = (v >> (16 - (bit & 7) - S)) & ((1 << S) - 1);
                        sum += ONES[v & 15];
                    }
                    mask[(long)(gy[i] + oy) * w + gx[i] + ox] = (unsigned char)(sum * 255 / (S * S));
                }
            }
        }
    }
    UnlockPixels(pm);
    SetGWorld(save_port, save_dev);
    DisposeGWorld(gw);
    return last_row_end;
}
