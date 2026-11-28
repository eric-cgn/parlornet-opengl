/* ParlorNet Play's core: the widgets. See ui.h. */
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"

#define HITS 400
#define K_BUTTON 1
#define K_FIELD 2
#define K_SCROLL 3
#define K_BOARD 4
#define K_BLOCK 5               /* a modal's backdrop: takes clicks so nothing under it does */

typedef struct {
    int id, kind, layer, focusable;
    ui_rect r, clip;
    int clipped;
    char label[48];
    ui_field_t *field;
    ui_board_fn board;
} hit;

static hit hits[2][HITS];
static int nhits[2], cur;       /* hits[cur]: the frame being drawn, or between frames the last one drawn, which input uses */
static int layer, top_layer, last_top;
static ui_rect clip_stack[8];
static int nclip;

static int pressed, press_touch, activated, hovered, focus, kbd_focus, escaped;
static float press_y, press_sy;
static int press_scroll;        /* the scroll area under the press, which a finger can drag */
static int dragging;
static ui_field_t *field_on;    /* the field the platform's text input is feeding */
static int field_id;
static ui_board_fn board_fn;
static int board_down;

static char toast_text[160];
static int toast_good;
static double toast_until;

#define SCROLLS 16
static struct { int id; float y, max; } scrolls[SCROLLS];
static int scroll_stack[4], nscroll;

int ui_id(const char *name, int n) {
    unsigned h = 2166136261u;
    while (*name) { h ^= (unsigned char)*name++; h *= 16777619u; }
    h ^= (unsigned)n; h *= 16777619u;
    return (int)(h & 0x3fffffff) | 1;
}

float ui_scale(void) { return gx_w() >= 2600 ? 1.35f : 1.0f; }

void ui_begin(void) {
    cur ^= 1;
    nhits[cur] = 0;
    layer = 0; top_layer = 0; nclip = 0; nscroll = 0;
    escaped = escaped == 2 ? 0 : escaped;
}

static hit *add(int id, int kind, float x, float y, float w, float h, const char *label) {
    hit *t;
    if (nhits[cur] >= HITS) return 0;
    t = &hits[cur][nhits[cur]++];
    memset(t, 0, sizeof *t);
    t->id = id; t->kind = kind; t->layer = layer;
    t->r.x = x; t->r.y = y; t->r.w = w; t->r.h = h;
    if (nclip) { t->clip = clip_stack[nclip - 1]; t->clipped = 1; }
    t->focusable = kind == K_BUTTON || kind == K_FIELD || kind == K_BOARD;
    if (label) { strncpy(t->label, label, sizeof t->label - 1); }
    return t;
}

static int took(int id) {
    if (activated == id) { activated = 0; return 1; }
    return 0;
}

int ui_button(int id, float x, float y, float w, float h, const char *label, int kind, int enabled) {
    float s = ui_scale(), size = (h >= 40 * s ? 16 : 14) * s;
    unsigned fill = UI_CARD2, ink = UI_INK, edge = UI_LINE;
    gx_box b;
    hit *t = enabled ? add(id, K_BUTTON, x, y, w, h, label) : 0;
    int down = pressed == id && enabled;
    memset(&b, 0, sizeof b);
    if (kind == UI_PRIMARY) { fill = UI_ACCENT; ink = UI_ACCENT_INK; edge = 0xb98220; }
    else if (kind == UI_DANGER_B) { fill = 0x3a2321; ink = 0xffd8d3; edge = 0x6d3530; }
    else if (kind == UI_ON) { fill = 0x2b2518; edge = UI_ACCENT; }
    if (hovered == id && enabled && kind != UI_QUIET) fill = gx_shade(fill, 0.08f);
    b.color = fill; b.radius = 9 * s; b.line = kind == UI_ON ? 2 * s : 1 * s; b.edge = edge;
    b.alpha = enabled ? 1 : 0.45f; b.edge_alpha = b.alpha;
    if (kind != UI_QUIET) gx_rect(x, y + (down ? 1 : 0), w, h, &b);
    gx_text(label, x + w / 2, y + h / 2 + (down ? 1 : 0), size, kind == UI_PRIMARY ? 700 : 600,
            kind == UI_QUIET ? UI_ACCENT2 : ink, enabled ? 1 : 0.5f, GX_CENTER);
    (void)t;
    return enabled && took(id);
}

int ui_icon_button(int id, float x, float y, float size, int icon, const char *label, int badge) {
    gx_box b;
    float s = ui_scale(), pad = size * 0.2f;
    memset(&b, 0, sizeof b);
    add(id, K_BUTTON, x, y, size, size, label);
    b.color = hovered == id ? 0x2f363e : UI_CARD2; b.radius = 9 * s; b.line = 1 * s; b.edge = UI_LINE;
    gx_rect(x, y, size, size, &b);
    gx_icon(icon, x + pad, y + pad, size - 2 * pad, UI_INK, 1);
    if (badge) {
        char n[8];
        float r = 9 * s;
        int k = 0;
        if (badge > 9) { n[k++] = '9'; n[k++] = '+'; } else n[k++] = (char)('0' + badge);
        n[k] = 0;
        gx_fill(x + size - r * 1.4f, y - r * 0.4f, r * 2, r * 2, UI_DANGER, 1, r);
        gx_text(n, x + size - r * 0.4f, y + r * 0.6f, 11 * s, 700, 0xffffff, 1, GX_CENTER);
    }
    return took(id);
}

int ui_check(int id, float x, float y, float w, const char *label, int on) {
    float s = ui_scale(), h = 36 * s, bx = 22 * s;
    gx_box b;
    memset(&b, 0, sizeof b);
    add(id, K_BUTTON, x, y, w, h, label);
    b.color = on ? UI_ACCENT : 0x12161a; b.radius = 5 * s; b.line = 1.5f * s; b.edge = on ? UI_ACCENT : UI_LINE;
    gx_rect(x, y + (h - bx) / 2, bx, bx, &b);
    if (on) gx_icon(GX_I_CHECK, x + 2 * s, y + (h - bx) / 2 + 2 * s, bx - 4 * s, UI_ACCENT_INK, 1);
    gx_text(label, x + bx + 10 * s, y + h / 2, 15 * s, 400, UI_INK, 1, GX_LEFT);
    return took(id);
}

int ui_link(int id, float x, float y, const char *text, float size) {
    float w = gx_measure(text, size, 600), s = ui_scale();
    add(id, K_BUTTON, x - 2 * s, y - size * 0.75f, w + 4 * s, size * 1.5f, text);
    gx_text(text, x, y, size, 600, hovered == id ? 0xffffff : UI_INK, 1, GX_LEFT);
    gx_fill(x, y + size * 0.62f, w, 1 * s, UI_ACCENT2, hovered == id ? 1 : 0.45f, 0);
    return took(id);
}

void ui_field_set(ui_field_t *f, const char *text) {
    strncpy(f->text, text, UI_FIELD_MAX - 1);
    f->text[UI_FIELD_MAX - 1] = 0;
    f->caret = (int)strlen(f->text);
    if (field_on == f) pf_text_begin(f->text, f->kind, f->max ? f->max : UI_FIELD_MAX - 1, "", 0, 0, 1, 1);
}

static int field_enter;

int ui_field(int id, float x, float y, float w, float h, ui_field_t *f, const char *placeholder, const char *label) {
    float s = ui_scale(), size = 16 * s, pad = 12 * s, tw, cx, shift = 0;
    int on = field_on == f && field_id == id;
    hit *t = add(id, K_FIELD, x, y, w, h, label);
    gx_box b;
    if (t) t->field = f;
    memset(&b, 0, sizeof b);
    b.color = 0x12161a; b.radius = 9 * s; b.line = (on ? 2 : 1) * s; b.edge = on ? UI_ACCENT : UI_LINE;
    gx_rect(x, y, w, h, &b);
    gx_clip(x + pad / 2, y, w - pad, h);
    if (!f->text[0] && placeholder && !on) gx_text(placeholder, x + pad, y + h / 2, size, 400, UI_MUTED, 0.8f, GX_LEFT);
    tw = gx_measure_n(f->text, f->caret, size, 400);
    if (tw > w - 2 * pad) shift = tw - (w - 2 * pad);
    gx_text(f->text, x + pad - shift, y + h / 2, size, 400, UI_INK, 1, GX_LEFT);
    if (on) {
        cx = x + pad - shift + tw;
        gx_fill(cx, y + h * 0.22f, 1.5f * s, h * 0.56f, UI_INK, 1, 0);
        pf_text_place((int)x, (int)y, (int)w, (int)h);
    }
    if (nclip) gx_clip(clip_stack[nclip - 1].x, clip_stack[nclip - 1].y, clip_stack[nclip - 1].w, clip_stack[nclip - 1].h);
    else gx_unclip();
    if (on && field_enter) { field_enter = 0; return 1; }
    return 0;
}

float ui_para(const char *text, float x, float y, float w, float size, int weight, unsigned color, int draw) {
    char line[256];
    float lh = size * 1.4f, yy = y;
    const char *p = text;
    while (*p) {
        int n = 0, last_space = -1, i;
        /* the longest run of words that fits; a word longer than the line is cut */
        while (p[n] && p[n] != '\n') {
            if (p[n] == ' ') last_space = n;
            if (gx_measure_n(p, n + 1, size, weight) > w && n > 0) break;
            n++;
        }
        if (p[n] && p[n] != '\n' && last_space > 0) n = last_space;
        for (i = 0; i < n && i < (int)sizeof line - 1; i++) line[i] = p[i];
        line[i] = 0;
        if (draw) gx_text(line, x, yy + lh / 2, size, weight, color, 1, GX_LEFT);
        yy += lh;
        p += n;
        while (*p == ' ') p++;
        if (*p == '\n') p++;
    }
    return yy - y;
}

static int scroll_slot(int id) {
    int i, free_ = -1;
    for (i = 0; i < SCROLLS; i++) { if (scrolls[i].id == id) return i; if (!scrolls[i].id && free_ < 0) free_ = i; }
    if (free_ < 0) free_ = 0;
    scrolls[free_].id = id; scrolls[free_].y = 0;
    return free_;
}

float ui_scroll_begin(int id, float x, float y, float w, float h, float content_h) {
    int k = scroll_slot(id);
    float max = content_h - h;
    add(id, K_SCROLL, x, y, w, h, 0);
    scrolls[k].max = max > 0 ? max : 0;
    if (scrolls[k].y > scrolls[k].max) scrolls[k].y = scrolls[k].max;
    if (scrolls[k].y < 0) scrolls[k].y = 0;
    if (nclip < 8) { clip_stack[nclip].x = x; clip_stack[nclip].y = y; clip_stack[nclip].w = w; clip_stack[nclip].h = h; nclip++; }
    gx_clip(x, y, w, h);
    if (nscroll < 4) scroll_stack[nscroll++] = k;
    if (scrolls[k].max > 0) {
        float bar = h * h / content_h, at = y + (h - bar) * scrolls[k].y / scrolls[k].max;
        gx_fill(x + w - 5 * ui_scale(), at, 3 * ui_scale(), bar, UI_LINE, 1, 2);
    }
    return -scrolls[k].y;
}

void ui_scroll_end(void) {
    if (nscroll) nscroll--;
    if (nclip) nclip--;
    if (nclip) gx_clip(clip_stack[nclip - 1].x, clip_stack[nclip - 1].y, clip_stack[nclip - 1].w, clip_stack[nclip - 1].h);
    else gx_unclip();
}

ui_rect ui_modal_begin(int id, float w, float h, const char *title, int *closed) {
    float s = ui_scale(), W = gx_w(), H = gx_h(), x, y;
    gx_box b;
    ui_rect in;
    layer++;
    top_layer = layer;
    if (w > W - 24 * s) w = W - 24 * s;
    if (h > H - 24 * s) h = H - 24 * s;
    x = (W - w) / 2; y = (H - h) / 2;
    add(0, K_BLOCK, 0, 0, W, H, 0);
    gx_fill(0, 0, W, H, 0x06080a, 0.6f, 0);
    memset(&b, 0, sizeof b);
    b.color = UI_CARD; b.radius = 14 * s; b.line = 1 * s; b.edge = UI_LINE;
    gx_rect(x, y, w, h, &b);
    gx_text(title, x + 22 * s, y + 30 * s, 19 * s, 600, UI_HEAD, 1, GX_LEFT);
    if (ui_icon_button(id, x + w - 50 * s, y + 10 * s, 38 * s, GX_I_CLOSE, "Close", 0) && closed) *closed = 1;
    if (escaped == 1 && closed && last_top == layer) { *closed = 1; escaped = 2; }
    in.x = x + 22 * s; in.y = y + 58 * s; in.w = w - 44 * s; in.h = h - 76 * s;
    return in;
}

void ui_modal_end(void) { if (layer) layer--; }

void ui_board(int id, float x, float y, float w, float h, ui_board_fn fn) {
    hit *t = add(id, K_BOARD, x, y, w, h, "the board");
    if (t) t->board = fn;
}

void ui_toast(const char *text, int good) {
    strncpy(toast_text, text, sizeof toast_text - 1);
    toast_good = good;
    toast_until = pf_now_ms() + 4200;
    pf_say(text);
    pf_timer(90, 4300);
    if (!good) pf_sound(PF_SND_BAD);
}

static hit *find(int id) {
    int i, o = cur ^ 1;
    for (i = 0; i < nhits[cur]; i++) if (hits[cur][i].id == id) return &hits[cur][i];
    for (i = 0; i < nhits[o]; i++) if (hits[o][i].id == id) return &hits[o][i];
    return 0;
}

void ui_end(void) {
    float s = ui_scale();
    hit *f = focus && kbd_focus ? find(focus) : 0;
    last_top = top_layer;
    if (f && f->kind != K_BOARD) {
        gx_box b;
        memset(&b, 0, sizeof b);
        b.radius = 11 * s; b.line = 3 * s; b.edge = UI_FOCUS; b.fill = GX_NOFILL;
        gx_rect(f->r.x - 3 * s, f->r.y - 3 * s, f->r.w + 6 * s, f->r.h + 6 * s, &b);
    }
    if (toast_text[0] && pf_now_ms() < toast_until) {
        float W = gx_w(), H = gx_h(), tw = gx_measure(toast_text, 15 * s, 400) + 28 * s;
        gx_box b;
        if (tw > W - 24 * s) tw = W - 24 * s;
        memset(&b, 0, sizeof b);
        b.color = toast_good ? 0x1f3a2d : 0x3a2321; b.radius = 10 * s; b.line = 1 * s; b.edge = toast_good ? 0x2f6b4f : 0x6d3530;
        gx_rect((W - tw) / 2, H - 64 * s, tw, 40 * s, &b);
        gx_text(toast_text, W / 2, H - 44 * s, 15 * s, 400, toast_good ? 0xd7f7e6 : 0xffe1dc, 1, GX_CENTER);
    } else toast_text[0] = 0;
}

int ui_focused(void) { return focus; }
int ui_board_has_focus(void) { hit *f = focus ? find(focus) : 0; return f && f->kind == K_BOARD; }

static void field_close(void) {
    if (field_on) pf_text_end();
    field_on = 0; field_id = 0;
}

static void field_open(hit *t) {
    ui_field_t *f = t->field;
    if (field_on == f && field_id == t->id) return;
    field_on = f; field_id = t->id;
    pf_text_begin(f->text, f->kind, f->max ? f->max : UI_FIELD_MAX - 1, t->label, (int)t->r.x, (int)t->r.y, (int)t->r.w, (int)t->r.h);
}

static void set_focus(hit *t, int by_key) {
    focus = t ? t->id : 0;
    kbd_focus = by_key;
    if (t && t->kind == K_FIELD) field_open(t); else field_close();
    if (t && by_key) pf_say(t->label[0] ? t->label : "");
    pf_redraw();
}

void ui_focus(int id) { set_focus(id ? find(id) : 0, 1); }

/* the topmost box under the point, in the top layer of the last frame drawn */
static hit *under(float x, float y) {
    int i, o = cur, tl = 0;
    for (i = 0; i < nhits[o]; i++) if (hits[o][i].layer > tl) tl = hits[o][i].layer;
    for (i = nhits[o] - 1; i >= 0; i--) {
        hit *t = &hits[o][i];
        if (t->layer != tl) continue;
        if (x < t->r.x || y < t->r.y || x >= t->r.x + t->r.w || y >= t->r.y + t->r.h) continue;
        if (t->clipped && (x < t->clip.x || y < t->clip.y || x >= t->clip.x + t->clip.w || y >= t->clip.y + t->clip.h)) continue;
        if (t->kind == K_SCROLL) continue;          /* what's in it comes first; the area itself only scrolls */
        return t;
    }
    return 0;
}
static hit *scroll_under(float x, float y) {
    int i, o = cur;
    for (i = nhits[o] - 1; i >= 0; i--) {
        hit *t = &hits[o][i];
        if (t->kind == K_SCROLL && x >= t->r.x && y >= t->r.y && x < t->r.x + t->r.w && y < t->r.y + t->r.h) return t;
    }
    return 0;
}

int ui_pointer(int kind, float x, float y, int id, int touch, int mods) {
    hit *t;
    if (board_down && board_fn) {
        board_fn(kind, x, y, id, touch, mods);
        if (kind == PN_UP || kind == PN_CANCEL) board_down = 0;
        return 1;
    }
    if (kind == PN_DOWN) {
        hit *sc = scroll_under(x, y);
        t = under(x, y);
        pressed = t ? t->id : 0; press_touch = touch;
        press_y = y; dragging = 0;
        press_scroll = sc ? scroll_slot(sc->id) + 1 : 0;
        press_sy = sc ? scrolls[press_scroll - 1].y : 0;
        if (t && t->kind == K_BOARD && t->board) {
            board_fn = t->board; board_down = 1;
            if (focus != t->id) { focus = t->id; kbd_focus = 0; field_close(); }
            t->board(kind, x, y, id, touch, mods);
        } else if (!t || t->kind != K_FIELD) { if (field_on) field_close(); kbd_focus = 0; }
        pf_redraw();
        return t != 0;
    }
    if (kind == PN_MOVE) {
        int h;
        if (pressed && press_scroll && press_touch && !dragging && (y - press_y > 8 || press_y - y > 8)) dragging = 1;
        if (press_scroll && press_touch && dragging) {
            scrolls[press_scroll - 1].y = press_sy - (y - press_y);
            pf_redraw();
            return 1;
        }
        t = under(x, y);
        h = t ? t->id : 0;
        if (t && t->kind == K_BOARD && t->board && !pressed) t->board(kind, x, y, id, touch, mods);
        if (h != hovered) { hovered = h; pf_redraw(); }
        return t != 0;
    }
    if (kind == PN_UP) {
        t = under(x, y);
        if (t && pressed == t->id && !dragging) {
            if (t->kind == K_BUTTON) { activated = t->id; if (focus != t->id) { focus = 0; kbd_focus = 0; } }
            else if (t->kind == K_FIELD) set_focus(t, 0);
        }
        pressed = 0; dragging = 0; press_scroll = 0;
        pf_redraw();
        return t != 0;
    }
    if (kind == PN_CANCEL || kind == PN_LEAVE) {
        if (kind == PN_LEAVE) { hovered = 0; t = under(x, y); (void)t; }
        if (kind == PN_CANCEL) { pressed = 0; dragging = 0; press_scroll = 0; }
        pf_redraw();
    }
    return 0;
}

int ui_wheel(float x, float y, float dx, float dy) {
    hit *t = scroll_under(x, y);
    (void)dx;
    if (!t) return 0;
    scrolls[scroll_slot(t->id)].y += dy;
    pf_redraw();
    return 1;
}

int ui_key(int key, int mods, int intext) {
    hit *f = focus ? find(focus) : 0;
    if (key == PN_K_TAB) {
        int i, o = cur, tl = 0, n = 0, at = -1, list[HITS];
        for (i = 0; i < nhits[o]; i++) if (hits[o][i].layer > tl) tl = hits[o][i].layer;
        for (i = 0; i < nhits[o]; i++) if (hits[o][i].layer == tl && hits[o][i].focusable) { if (hits[o][i].id == focus) at = n; list[n++] = i; }
        if (!n) return 1;
        at = at < 0 ? (mods & PN_SHIFT ? n - 1 : 0) : (at + (mods & PN_SHIFT ? n - 1 : 1)) % n;
        set_focus(&hits[o][list[at]], 1);
        return 1;
    }
    if (key == PN_K_ESC) {
        if (field_on) { field_close(); kbd_focus = 1; pf_redraw(); return 1; }
        if (last_top > 0) { escaped = 1; pf_redraw(); return 1; }
        return 0;
    }
    if (f && f->kind == K_FIELD && intext) {
        if (key == PN_K_ENTER) { field_enter = 1; pf_redraw(); return 1; }
        return 0;               /* the platform's input takes the rest */
    }
    if (f && f->kind == K_BUTTON && kbd_focus && (key == PN_K_ENTER || key == ' ')) { activated = f->id; pf_redraw(); return 1; }
    if (f && f->kind == K_FIELD && !intext && (key == PN_K_ENTER || key == ' ')) { field_open(f); return 1; }
    return 0;
}

void ui_text_input(const char *value, int caret) {
    if (!field_on) return;
    strncpy(field_on->text, value, UI_FIELD_MAX - 1);
    field_on->text[UI_FIELD_MAX - 1] = 0;
    field_on->caret = caret < 0 ? 0 : caret > (int)strlen(field_on->text) ? (int)strlen(field_on->text) : caret;
    pf_redraw();
}
