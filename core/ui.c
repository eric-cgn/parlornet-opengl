/* ParlorNet Play's core: the widgets. See ui.h. */
#include <string.h>
#include <math.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "ui.h"
#include "str.h"

#define HITS 600
#define K_BUTTON 1
#define K_FIELD 2
#define K_SCROLL 3
#define K_BOARD 4
#define K_BLOCK 5               /* a modal's backdrop: takes clicks so nothing under it does */
#define K_SLIDER 6

typedef struct {
    int id, kind, layer, focusable, check, scroll, link;
    ui_rect r, clip;
    int clipped;
    char label[400];
    ui_field_t *field;
    ui_board_fn board;
    int *value, min, max;
} hit;

static hit hits[2][HITS];
static int nhits[2], cur;       /* hits[cur]: the frame being drawn, or between frames the last one drawn, which input uses */
static int layer, top_layer, last_top;
static ui_rect clip_stack[8];
static int nclip;

static int pressed, press_touch, activated, hovered, focus, kbd_focus, escaped;
static float press_y, press_sy;
static float point_x = -1, point_y = -1;    /* where the pointer was last, for the keys that scroll the area under it */
static int press_scroll;        /* the scroll area under the press, which a finger can drag */
static int dragging;
static ui_field_t *field_on;    /* the field the platform's text input is feeding */
static int field_id;
static ui_board_fn board_fn;
static int board_down;
static hit *slide;              /* the slider being dragged */
static int slid;                /* the id of a slider that changed, until it is drawn */
static int board_cursor, cursor_now = -1;
static int bar_drag;            /* 1 + the scroll area whose bar is being dragged */
static float bar_grab;          /* where in the bar the pointer took hold, in points from its top */
static int frame_no;

static char toast_text[160];
static int toast_good;
static double toast_until;

#define SCROLLS 24
/* One scroll area. y is where it is scrolled to. A drag sets it directly. After a release vy keeps it moving, slowed by
 * friction. A wheel step, a key and the stick to the bottom ease y toward tgt, with ease 1 for the player's own and
 * 2 for the area's. follow says that the area shows its end and keeps showing it as the contents grow. */
static struct {
    int id, seen, layer, ease, sticky, follow, unread, news;
    float y, max, top, h, x, w, content, vy, tgt;
} scrolls[SCROLLS];
static int scroll_stack[4], nscroll;

/* The motion of a fling. The friction is 0.95 for every 16.7 ms. That is the rate 3.07 in e^(-rate * seconds), so after t seconds the
 * speed is v * e^(-3.07 t) and the way gone is v * (1 - e^(-3.07 t)) / 3.07. Both hold for any t, so the frame rate does not change
 * where a fling ends. */
#define FLING_RATE 3.07
#define STOP_SPEED 0.5          /* a fling slower than this many points a second is over */
#define START_SPEED 20.0        /* a release slower than this many points a second starts no fling */
#define MAX_SPEED 12000.0
#define EASE_TIME 0.08          /* in this many seconds a wheel step or a key closes 63 percent of the way to its end */
#define MAX_STEP 0.5            /* the longest time in seconds that one frame moves things, however long it was since the last */
#define PRECISE 40.0            /* a wheel delta under this many points comes from a device that sends exact distances */
#define SAMPLE_MS 100.0         /* the speed of a release is measured over this long */
#define SAMPLES 16
static double tick_at;          /* the clock at the last frame that moved things */
static int moving;              /* 1 while some area moves, and frames are asked for */
static struct { double t; float y; } samp[SAMPLES];
static int nsamp;
static int down, press_id, caught;

#define MIRROR (HITS * 80)
static char mirror_a[MIRROR], mirror_b[MIRROR];
static char *mirror_sent = mirror_a, *mirror_next = mirror_b;     /* the list the platform has, and the next */

int ui_id(const char *name, int n) {
    unsigned h = 2166136261u;
    while (*name) { h ^= (unsigned char)*name++; h *= 16777619u; }
    h ^= (unsigned)n; h *= 16777619u;
    return (int)(h & 0x3fffffff) | 1;
}

float ui_scale(void) { return gx_w() >= 2600 ? 1.35f : 1.0f; }

static void tick(void);
void ui_begin(void) {
    cur ^= 1;
    nhits[cur] = 0;
    layer = 0; top_layer = 0; nclip = 0; nscroll = 0;
    frame_no++;
    escaped = escaped == 2 ? 0 : escaped;
    tick();
}

static hit *add(int id, int kind, float x, float y, float w, float h, const char *label) {
    hit *t;
    if (nhits[cur] >= HITS) return 0;
    t = &hits[cur][nhits[cur]++];
    memset(t, 0, sizeof *t);
    t->id = id; t->kind = kind; t->layer = layer;
    t->r.x = x; t->r.y = y; t->r.w = w; t->r.h = h;
    t->scroll = nscroll ? scroll_stack[nscroll - 1] + 1 : 0;
    if (nclip) { t->clip = clip_stack[nclip - 1]; t->clipped = 1; }
    t->focusable = kind == K_BUTTON || kind == K_FIELD || kind == K_BOARD || kind == K_SLIDER;
    if (label) s_cpy(t->label, label, sizeof t->label);
    return t;
}

/* clips to the box, inside the clip already set; ui_unclip_in() goes back to that */
void ui_clip(float x, float y, float w, float h) {
    if (nclip) {
        ui_rect c = clip_stack[nclip - 1];
        float x1 = x + w, y1 = y + h;
        if (x < c.x) x = c.x;
        if (y < c.y) y = c.y;
        if (x1 > c.x + c.w) x1 = c.x + c.w;
        if (y1 > c.y + c.h) y1 = c.y + c.h;
        w = x1 - x; h = y1 - y;
        if (w < 0) w = 0;
        if (h < 0) h = 0;
    }
    gx_clip(x, y, w, h);
}
void ui_unclip(void) {
    if (nclip) gx_clip(clip_stack[nclip - 1].x, clip_stack[nclip - 1].y, clip_stack[nclip - 1].w, clip_stack[nclip - 1].h);
    else gx_unclip();
}

/* A press that is taken changes what the screen shows after the frame that took it was drawn, so another frame follows. */
static int took(int id) {
    if (activated == id) { activated = 0; pf_redraw(); return 1; }
    return 0;
}

int ui_button(int id, float x, float y, float w, float h, const char *label, int kind, int enabled) {
    float s = ui_scale(), size = (h >= 40 * s ? 16 : 14) * s;
    unsigned fill = UI_CARD2, ink = UI_INK, edge = UI_LINE;
    gx_box b;
    int down = pressed == id && enabled;
    if (enabled) add(id, K_BUTTON, x, y, w, h, label);
    memset(&b, 0, sizeof b);
    if (kind == UI_HIT) return enabled && took(id);
    if (kind == UI_SMALL) {
        size = 13 * s;
        gx_text(label, x + w / 2, y + h / 2 + (down ? 1 : 0), size, 600, hovered == id ? 0xffd8d3 : 0xd9a29b, enabled ? 1 : 0.5f, GX_CENTER);
        gx_fill(x + w / 2 - gx_measure(label, size, 600) / 2, y + h / 2 + size * 0.62f, gx_measure(label, size, 600), 1 * s,
                0xd9a29b, hovered == id ? 0.9f : 0.4f, 0);
        return enabled && took(id);
    }
    if (kind == UI_PRIMARY) { fill = UI_ACCENT; ink = UI_ACCENT_INK; edge = 0xb98220; }
    else if (kind == UI_DANGER_B) { fill = 0x3a2321; ink = 0xffd8d3; edge = 0x6d3530; }
    else if (kind == UI_ON) { fill = 0x2b2518; edge = UI_ACCENT; }
    if (hovered == id && enabled && kind != UI_QUIET) fill = gx_shade(fill, 0.08f);
    b.color = fill; b.radius = 9 * s; b.line = kind == UI_ON ? 2 * s : 1 * s; b.edge = edge;
    b.alpha = enabled ? 1 : 0.45f; b.edge_alpha = b.alpha;
    if (kind != UI_QUIET) gx_rect(x, y + (down ? 1 : 0), w, h, &b);
    ui_clip(x + 2, y, w - 4, h);
    gx_text(label, x + w / 2, y + h / 2 + (down ? 1 : 0), size, kind == UI_PRIMARY ? 700 : 600,
            kind == UI_QUIET ? (hovered == id ? 0xffffff : UI_ACCENT2) : ink, enabled ? 1 : 0.5f, GX_CENTER);
    ui_unclip();
    return enabled && took(id);
}

int ui_icon_button(int id, float x, float y, float size, int icon, const char *label, int badge) {
    gx_box b;
    float s = ui_scale(), pad = size * 0.2f;
    memset(&b, 0, sizeof b);
    add(id, K_BUTTON, x, y, size, size, label);
    b.color = hovered == id ? 0x2f363e : UI_CARD2; b.radius = 9 * s; b.line = 1 * s; b.edge = UI_LINE;
    gx_rect(x, y + (pressed == id ? 1 : 0), size, size, &b);
    gx_icon(icon, x + pad, y + pad + (pressed == id ? 1 : 0), size - 2 * pad, UI_INK, 1);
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

static char tip_text[200];
static ui_rect tip_at;
static int tip_frame, tip_layer;
void ui_tip(const char *note, float x, float y, float w, float h) {
    s_cpy(tip_text, note, sizeof tip_text);
    tip_at.x = x; tip_at.y = y; tip_at.w = w; tip_at.h = h;
    tip_frame = 1; tip_layer = layer;
}

int ui_button_off(int id, float x, float y, float w, float h, const char *label, int show, const char *note) {
    float s = ui_scale();
    gx_box b;
    add(id, K_BUTTON, x, y, w, h, label);
    memset(&b, 0, sizeof b);
    b.color = UI_CARD2; b.radius = 9 * s; b.line = 1 * s; b.edge = UI_LINE; b.alpha = 0.45f; b.edge_alpha = 0.45f;
    gx_rect(x, y, w, h, &b);
    if (show && label[0]) {
        ui_clip(x + 2, y, w - 4, h);
        gx_text(label, x + w / 2, y + h / 2, (h >= 40 * s ? 15 : 14) * s, 600, UI_INK, 0.5f, GX_CENTER);
        ui_unclip();
    }
    if (hovered == id && note) ui_tip(note, x, y, w, h);
    return took(id);
}

/* A check box with its label, h high and w wide, all of it pressed. With id 0 it is only drawn: the platform has a
 * control of its own over it. */
int ui_check_h(int id, float x, float y, float w, float h, const char *label, int on) {
    float s = ui_scale(), bx = 22 * s;
    gx_box b;
    hit *t = 0;
    memset(&b, 0, sizeof b);
    if (id) t = add(id, K_BUTTON, x, y, w, h, label);
    if (t) t->check = on ? 2 : 1;
    b.color = on ? UI_ACCENT : 0x12161a; b.radius = 5 * s; b.line = 1.5f * s; b.edge = on ? UI_ACCENT : id && hovered == id ? 0x5a6573 : UI_LINE;
    gx_rect(x, y + (h - bx) / 2, bx, bx, &b);
    if (on) gx_icon(GX_I_CHECK, x + 2 * s, y + (h - bx) / 2 + 2 * s, bx - 4 * s, UI_ACCENT_INK, 1);
    gx_text(label, x + bx + 10 * s, y + h / 2, 15 * s, 400, UI_INK, 1, GX_LEFT);
    return id && took(id);
}
int ui_check(int id, float x, float y, float w, const char *label, int on) { return ui_check_h(id, x, y, w, 36 * ui_scale(), label, on); }

int ui_link(int id, float x, float y, const char *text, float size) {
    float w = gx_measure(text, size, 600), s = ui_scale();
    hit *t = add(id, K_BUTTON, x - 2 * s, y - size * 0.75f, w + 4 * s, size * 1.5f, text);
    if (t) t->link = 1;
    gx_text(text, x, y, size, 600, hovered == id ? 0xffffff : UI_INK, 1, GX_LEFT);
    gx_fill(x, y + size * 0.62f, w, 1 * s, UI_ACCENT2, hovered == id ? 1 : 0.45f, 0);
    return took(id);
}

/* a link in a quiet style: muted, with a faint underline. Unseen when show is 0, but still in the focus order. */
int ui_link_quiet(int id, float x, float y, const char *text, float size, int show) {
    float w = gx_measure(text, size, 400), s = ui_scale();
    hit *t = add(id, K_BUTTON, x - 2 * s, y - size * 0.75f, w + 4 * s, size * 1.5f, text);
    if (t) t->link = 1;
    if (show) {
        gx_text(text, x, y, size, 400, hovered == id ? 0xffffff : UI_MUTED, 1, GX_LEFT);
        gx_fill(x, y + size * 0.62f, w, 1 * s, UI_MUTED, hovered == id ? 0.9f : 0.35f, 0);
    }
    return took(id);
}

void ui_field_set(ui_field_t *f, const char *text) {
    s_cpy(f->text, text, UI_FIELD_MAX);
    f->caret = (int)strlen(f->text);
    if (field_on == f) pf_text_begin(f->text, f->kind, f->max ? f->max : UI_FIELD_MAX - 1, "", 0, 0, 1, 1);
}

static int field_enter;

int ui_field(int id, float x, float y, float w, float h, ui_field_t *f, const char *placeholder, const char *label) {
    float s = ui_scale(), size = 16 * s, pad = 12 * s, tw, cx, shift = 0;
    int on = field_on == f && field_id == id;
    char shown[UI_FIELD_MAX];
    hit *t = add(id, K_FIELD, x, y, w, h, label);
    gx_box b;
    if (t) t->field = f;
    memset(&b, 0, sizeof b);
    b.color = 0x12161a; b.radius = 9 * s; b.line = (on ? 2 : 1) * s; b.edge = on ? UI_ACCENT : hovered == id ? 0x4a5461 : UI_LINE;
    gx_rect(x, y, w, h, &b);
    if (f->kind == 2) {
        int i, n = (int)strlen(f->text);
        for (i = 0; i < n && i < UI_FIELD_MAX - 1; i++) shown[i] = TX_BULLET[0];
        shown[i] = 0;
    } else s_cpy(shown, f->text, sizeof shown);
    ui_clip(x + pad / 2, y, w - pad, h);
    if (!f->text[0] && placeholder && !on) gx_text(placeholder, x + pad, y + h / 2, size, 400, UI_MUTED, 0.8f, GX_LEFT);
    tw = gx_measure_n(shown, f->caret, size, 400);
    if (tw > w - 2 * pad) shift = tw - (w - 2 * pad);
    gx_text(shown, x + pad - shift, y + h / 2, size, 400, UI_INK, 1, GX_LEFT);
    if (on) {
        cx = x + pad - shift + tw;
        gx_fill(cx, y + h * 0.22f, 1.5f * s, h * 0.56f, UI_INK, 1, 0);
        pf_text_place((int)x, (int)y, (int)w, (int)h);
    }
    ui_unclip();
    if (on && field_enter) { field_enter = 0; return 1; }
    return 0;
}

int ui_slider(int id, float x, float y, float w, float h, const char *label, int *value, int min, int max) {
    float s = ui_scale(), t = max > min ? (float)(*value - min) / (max - min) : 0, kx, r = 10 * s;
    hit *ht = add(id, K_SLIDER, x, y, w, h, label);
    if (ht) { ht->value = value; ht->min = min; ht->max = max; }
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    gx_fill(x + r, y + h / 2 - 3 * s, w - 2 * r, 6 * s, 0x12161a, 1, 3 * s);
    gx_fill(x + r, y + h / 2 - 3 * s, (w - 2 * r) * t, 6 * s, UI_ACCENT, 0.85f, 3 * s);
    kx = x + r + (w - 2 * r) * t;
    gx_fill(kx - r, y + h / 2 - r, 2 * r, 2 * r, hovered == id || slide == ht ? 0xffffff : 0xf0f2f4, 1, r);
    if (slid == id) { slid = 0; return 1; }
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

float ui_rich(const ui_seg *segs, int n, float x, float y, float w, float size, int draw, int *pressed_seg) {
    float lh = size * 1.4f, pen = x, line = y, s = ui_scale();
    int i;
    for (i = 0; i < n; i++) {
        const char *p = segs[i].text;
        int weight = segs[i].weight ? segs[i].weight : segs[i].link ? 600 : 400;
        unsigned color = segs[i].color ? segs[i].color : UI_INK;
        while (*p) {
            char word[96];
            int k = 0;
            float ww;
            if (*p == '\n') { pen = x; line += lh; p++; continue; }
            /* a word and the spaces after it */
            while (p[k] && p[k] != ' ' && p[k] != '\n' && k < 80) k++;
            while (p[k] == ' ' && k < 90) k++;
            memcpy(word, p, (size_t)k); word[k] = 0;
            ww = gx_measure(word, size, weight);
            if (pen > x && pen + gx_measure_n(word, (int)(strchr(word, ' ') ? strchr(word, ' ') - word : k), size, weight) > x + w) {
                pen = x; line += lh;
                if (word[0] == ' ') { p += k; continue; }
            }
            if (draw) {
                int lid = segs[i].link;
                if (lid) {
                    int len = k;
                    float lw;
                    while (len && word[len - 1] == ' ') len--;
                    lw = gx_measure_n(word, len, size, weight);
                    { hit *lh_ = add(lid, K_BUTTON, pen - 2 * s, line, lw + 4 * s, lh, segs[i].text); if (lh_) lh_->link = 1; }
                    gx_text(word, pen, line + lh / 2, size, weight, hovered == lid ? 0xffffff : color, 1, GX_LEFT);
                    gx_fill(pen, line + lh / 2 + size * 0.62f, lw, 1 * s, UI_ACCENT2, hovered == lid ? 1 : 0.45f, 0);
                    if (pressed_seg && activated == lid) { activated = 0; *pressed_seg = i; }
                } else gx_text(word, pen, line + lh / 2, size, weight, color, 1, GX_LEFT);
            }
            pen += ww;
            p += k;
        }
    }
    return line + lh - y;
}

static int scroll_slot(int id) {
    int i, free_ = -1;
    for (i = 0; i < SCROLLS; i++) { if (scrolls[i].id == id) return i; if (!scrolls[i].id && free_ < 0) free_ = i; }
    if (free_ < 0) free_ = 0;
    memset(&scrolls[free_], 0, sizeof scrolls[free_]);
    scrolls[free_].id = id; scrolls[free_].seen = -5; scrolls[free_].follow = 1;
    return free_;
}

/* ---- the motion of the scroll areas ---------------------------------------------------------------------------------- */
static void motion_start(void) {
    if (!moving) tick_at = pf_now_ms();
    moving = 1;
}
static float clampy(int k, float y) {
    if (y > scrolls[k].max) y = scrolls[k].max;
    return y < 0 ? 0 : y;
}
/* Called after the player moved area k. The area follows its end again once the player is at the end. */
static void note_pos(int k, float y) {
    if (!scrolls[k].sticky) return;
    scrolls[k].follow = y >= scrolls[k].max - 1;
    if (scrolls[k].follow) scrolls[k].unread = 0;
}
/* Stops area k where it is, on a whole point. */
static void halt(int k) {
    scrolls[k].vy = 0; scrolls[k].ease = 0;
    scrolls[k].y = clampy(k, (float)floor(scrolls[k].y + 0.5));
}
/* Puts area k at y at once. */
static void put(int k, float y) {
    scrolls[k].vy = 0; scrolls[k].ease = 0;
    scrolls[k].y = clampy(k, y);
    note_pos(k, scrolls[k].y);
}
/* Eases area k to y, as the player's own move. */
static void glide(int k, float y) {
    scrolls[k].vy = 0;
    scrolls[k].tgt = clampy(k, y);
    scrolls[k].ease = 1;
    note_pos(k, scrolls[k].tgt);
    motion_start();
    pf_redraw();
}
/* Moves area k for dt seconds. Returns 1 while it still moves. */
static int advance(int k, double dt) {
    float y;
    if (scrolls[k].vy != 0) {
        double e = exp(-FLING_RATE * dt), v = scrolls[k].vy;
        y = scrolls[k].y + (float)(v * (1 - e) / FLING_RATE);
        v *= e;
        if (y < 0 || y > scrolls[k].max) { y = clampy(k, y); v = 0; }
        if (fabs(v) < STOP_SPEED) v = 0;
        scrolls[k].y = y; scrolls[k].vy = (float)v;
        note_pos(k, y);
        if (v == 0) halt(k);
        return v != 0;
    }
    if (scrolls[k].ease) {
        scrolls[k].tgt = clampy(k, scrolls[k].tgt);
        y = scrolls[k].tgt + (scrolls[k].y - scrolls[k].tgt) * (float)exp(-dt / EASE_TIME);
        if (fabs(scrolls[k].tgt - y) < 0.3) { scrolls[k].y = scrolls[k].tgt; scrolls[k].ease = 0; return 0; }
        scrolls[k].y = y;
        return 1;
    }
    return 0;
}
static void tick(void) {
    double now, dt;
    int k, any = 0;
    if (!moving) return;
    now = pf_now_ms();
    dt = (now - tick_at) / 1000.0;
    tick_at = now;
    if (dt < 0) dt = 0;
    if (dt > MAX_STEP) dt = MAX_STEP;
    for (k = 0; k < SCROLLS; k++) if (scrolls[k].id && advance(k, dt)) any = 1;
    moving = any;
}
int ui_scroll_moving(void) { return moving; }

/* For the tests. Each area drawn in the last frame gets a line "scroll id y max", with its place and the most it can scroll in tenths of a
 * point. A last line "scrolls moving 1 0" or "scrolls moving 0 0" says whether any area moves. */
int ui_scroll_spots(char *out, int size) {
    int k, o = 0;
    for (k = 0; k < SCROLLS; k++) {
        if (!scrolls[k].id || scrolls[k].seen != frame_no) continue;
        o += s_fmt(out + o, size - o, "scroll %d %d %d\n", scrolls[k].id, (int)(scrolls[k].y * 10 + 0.5f), (int)(scrolls[k].max * 10 + 0.5f));
    }
    o += s_fmt(out + o, size - o, "scrolls moving %d 0\n", moving);
    return o;
}

/* The speed of the content in points a second, from the drag's last 100 ms. It is 0 when the finger rested before it let go. */
static float release_speed(double now) {
    int n = nsamp - 1, i = n;
    double dt, v;
    if (n < 0 || now - samp[n].t > SAMPLE_MS) return 0;
    while (i > 0 && samp[i - 1].t >= now - SAMPLE_MS) i--;
    if (i == n && i > 0) i--;
    while (i > 0 && samp[n].t - samp[i].t < 8) i--;
    dt = samp[n].t - samp[i].t;
    if (dt <= 0) return 0;
    v = -(samp[n].y - samp[i].y) / dt * 1000.0;
    if (v > MAX_SPEED) v = MAX_SPEED;
    if (v < -MAX_SPEED) v = -MAX_SPEED;
    return (float)v;
}
static void sample(double now, float y) {
    if (nsamp == SAMPLES) { memmove(samp, samp + 1, sizeof samp[0] * (SAMPLES - 1)); nsamp--; }
    samp[nsamp].t = now; samp[nsamp].y = y; nsamp++;
}

float ui_scroll_begin_ex(int id, float x, float y, float w, float h, float content_h, int flags) {
    int k = scroll_slot(id), fresh = frame_no - scrolls[k].seen > 1;
    float max = content_h - h;
    add(id, K_SCROLL, x, y, w, h, 0);
    scrolls[k].max = max > 0 ? max : 0; scrolls[k].top = y; scrolls[k].h = h;
    scrolls[k].x = x; scrolls[k].w = w; scrolls[k].content = content_h; scrolls[k].seen = frame_no; scrolls[k].layer = layer;
    if (scrolls[k].y > scrolls[k].max) scrolls[k].y = scrolls[k].max;
    if (scrolls[k].y < 0) scrolls[k].y = 0;
    scrolls[k].sticky = (flags & UI_SCROLL_FOLLOW) != 0;
    if (scrolls[k].sticky) {
        /* An area that was not drawn in the frame before is new again, and shows its end. */
        if (fresh) { scrolls[k].follow = 1; scrolls[k].unread = 0; scrolls[k].news = 0; scrolls[k].vy = 0; scrolls[k].ease = 0; }
        if (scrolls[k].news) { if (!scrolls[k].follow) scrolls[k].unread = 1; scrolls[k].news = 0; }
        if (scrolls[k].follow) {
            if (fresh) scrolls[k].y = scrolls[k].max;
            else if (scrolls[k].y < scrolls[k].max - 0.5f) { scrolls[k].tgt = scrolls[k].max; scrolls[k].ease = 2; motion_start(); }
        }
    }
    if (nclip < 8) { clip_stack[nclip].x = x; clip_stack[nclip].y = y; clip_stack[nclip].w = w; clip_stack[nclip].h = h; nclip++; }
    gx_clip(x, y, w, h);
    if (nscroll < 4) scroll_stack[nscroll++] = k;
    return -scrolls[k].y;
}
float ui_scroll_begin(int id, float x, float y, float w, float h, float content_h) {
    return ui_scroll_begin_ex(id, x, y, w, h, content_h, 0);
}

/* The scroll bar of area k, at its right edge, drawn over the contents: the thumb's box, and the wider box the pointer
 * can take hold of. It has none while the contents fit. */
static int bar_box(int k, ui_rect *thumb, ui_rect *zone) {
    float s = ui_scale(), pad = 2 * s, bw = 6 * s, len, range;
    if (scrolls[k].max <= 0 || scrolls[k].h < 24 * s) return 0;
    len = scrolls[k].h * scrolls[k].h / scrolls[k].content;
    if (len < 28 * s) len = 28 * s;
    if (len > scrolls[k].h - 2 * pad) len = scrolls[k].h - 2 * pad;
    range = scrolls[k].h - 2 * pad - len;
    thumb->w = bw; thumb->h = len;
    thumb->x = scrolls[k].x + scrolls[k].w - bw - pad;
    thumb->y = scrolls[k].top + pad + range * scrolls[k].y / scrolls[k].max;
    zone->x = thumb->x - 5 * s; zone->w = scrolls[k].x + scrolls[k].w - zone->x;
    zone->y = scrolls[k].top; zone->h = scrolls[k].h;
    return 1;
}

static void draw_bar(int k) {
    ui_rect t, z;
    float s = ui_scale();
    int on;
    if (!bar_box(k, &t, &z)) return;
    on = bar_drag == k + 1;
    gx_fill(t.x, z.y + 2 * s, t.w, z.h - 4 * s, UI_LINE, 0.45f, t.w / 2);
    gx_fill(t.x, t.y, t.w, t.h, UI_MUTED, on ? 0.95f : 0.65f, t.w / 2);
}

static int point_in(ui_rect r, float x, float y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

/* The scroll area with this id: where it is scrolled to, the most it can scroll, and its height. */
void ui_scroll_info(int id, float *y, float *max, float *h) {
    int k = scroll_slot(id);
    if (y) *y = scrolls[k].y;
    if (max) *max = scrolls[k].max;
    if (h) *h = scrolls[k].h;
}
void ui_scroll_to(int id, float y) {
    put(scroll_slot(id), y);
    pf_redraw();
}
/* The keys of a window that scrolls: the arrows a line (step) at a time, Page Up and Page Down a page less a line, Home and End.
 * The area eases to where the key puts it, and a key pressed again goes on from there. 1 when used. */
int ui_scroll_key(int id, int key, float step) {
    int k = scroll_slot(id);
    float d = 0, to = scrolls[k].ease == 1 ? scrolls[k].tgt : scrolls[k].y;
    if (key == PN_K_UP) d = -step;
    else if (key == PN_K_DOWN) d = step;
    else if (key == PN_K_PGUP) d = -(scrolls[k].h - step);
    else if (key == PN_K_PGDN) d = scrolls[k].h - step;
    else if (key == PN_K_HOME) to = 0;
    else if (key == PN_K_END) to = scrolls[k].max;
    else return 0;
    glide(k, to + d);
    return 1;
}
/* Something was added at the end of the area's contents. An area that follows its end and shows it goes on showing it. One
 * that the player scrolled up shows the new messages mark instead. Call before ui_scroll_begin_ex. */
void ui_scroll_news(int id) {
    scrolls[scroll_slot(id)].news = 1;
    pf_redraw();
}
/* takes the area to its end, which it follows again */
void ui_scroll_stick(int id) {
    int k = scroll_slot(id);
    scrolls[k].follow = 1; scrolls[k].unread = 0;
    glide(k, scrolls[k].max);
}
/* A scroll area a screen reader can reach: it is in the focus order, and the reader gets the label. Call after ui_scroll_begin. */
void ui_scroll_label(int id, const char *label) {
    int i;
    for (i = nhits[cur] - 1; i >= 0; i--) if (hits[cur][i].id == id && hits[cur][i].kind == K_SCROLL) {
        hits[cur][i].focusable = 1;
        s_cpy(hits[cur][i].label, label, sizeof hits[cur][i].label);
        return;
    }
}
/* One line of fixed-pitch text in segments, some of them links, never wrapped: each segment follows the one before it, so a column
 * is the same place on every line. Returns the line's height. A link pressed gives its segment's number in *pressed. */
float ui_mono(const ui_seg *segs, int n, float x, float y, float size, int draw, int *pressed_seg) {
    float lh = size * 1.4f, pen = x, s = ui_scale();
    int i;
    for (i = 0; i < n; i++) {
        int weight = TX_MONO | 400, len = (int)strlen(segs[i].text);
        unsigned color = segs[i].color ? segs[i].color : UI_INK;
        float ww = gx_measure_n(segs[i].text, len, size, weight);
        if (draw && len) {
            int lid = segs[i].link;
            if (lid) {
                hit *h_ = add(lid, K_BUTTON, pen - 2 * s, y, ww + 4 * s, lh, segs[i].text);
                if (h_) h_->link = 1;
                gx_text(segs[i].text, pen, y + lh / 2, size, weight, hovered == lid ? 0xffffff : color, 1, GX_LEFT);
                gx_fill(pen, y + lh / 2 + size * 0.62f, ww, 1 * s, UI_ACCENT2, hovered == lid ? 1 : 0.45f, 0);
                if (pressed_seg && activated == lid) { activated = 0; *pressed_seg = i; }
            } else gx_text(segs[i].text, pen, y + lh / 2, size, weight, color, 1, GX_LEFT);
        }
        pen += ww;
    }
    return lh;
}

/* The mark over the foot of an area that follows its end, shown when the player has scrolled up and more has come in. A press takes
 * the area to its end. */
static void draw_mark(int k) {
    float s = ui_scale(), size = 12.5f * s, bh = 26 * s, w = gx_measure("New messages", size, 600) + 28 * s, x, y;
    int id = ui_id("scrollmark", scrolls[k].id);
    gx_box b;
    x = scrolls[k].x + (scrolls[k].w - w) / 2;
    y = scrolls[k].top + scrolls[k].h - bh - 8 * s;
    add(id, K_BUTTON, x, y, w, bh, "New messages, press to go to the latest");
    memset(&b, 0, sizeof b);
    b.color = hovered == id ? 0x3a321f : 0x2b2518; b.radius = bh / 2; b.line = 1 * s; b.edge = UI_ACCENT; b.alpha = 0.94f;
    gx_rect(x, y + (pressed == id ? 1 : 0), w, bh, &b);
    gx_text("New messages", x + w / 2, y + bh / 2 + (pressed == id ? 1 : 0), size, 600, UI_ACCENT2, 1, GX_CENTER);
    if (took(id)) ui_scroll_stick(scrolls[k].id);
}

void ui_scroll_end(void) {
    if (nscroll) {
        int k = scroll_stack[nscroll - 1];
        draw_bar(k);
        if (scrolls[k].sticky && !scrolls[k].follow && scrolls[k].unread && scrolls[k].max > 0) draw_mark(k);
    }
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
    ui_clip(x + 22 * s, y, w - 80 * s, 58 * s);
    gx_text(title, x + 22 * s, y + 30 * s, 20 * s, 600 | TX_SERIF, UI_HEAD, 1, GX_LEFT);
    ui_unclip();
    if (ui_icon_button(id, x + w - 50 * s, y + 10 * s, 38 * s, GX_I_CLOSE, "Close", 0) && closed) *closed = 1;
    if (escaped == 1 && closed && last_top == layer) { *closed = 1; escaped = 2; }
    in.x = x + 22 * s; in.y = y + 58 * s; in.w = w - 44 * s; in.h = h - 76 * s;
    return in;
}

void ui_modal_end(void) { if (layer) layer--; }
/* the windows drawn after this are over the ones drawn before, as a window over a window is: Escape and the screen reader's
 * list go to the highest. ui_lower undoes it. */
void ui_raise(void) { layer++; }
void ui_lower(void) { if (layer) layer--; }

void ui_board(int id, float x, float y, float w, float h, ui_board_fn fn) {
    hit *t = add(id, K_BOARD, x, y, w, h, "the board");
    if (t) t->board = fn;
}

void ui_board_label(int id, const char *label) {
    int i;
    for (i = nhits[cur] - 1; i >= 0; i--) if (hits[cur][i].id == id) { s_cpy(hits[cur][i].label, label, sizeof hits[cur][i].label); return; }
}

void ui_cursor(int shape) { board_cursor = shape; }

void ui_toast(const char *text, int good) {
    s_cpy(toast_text, text, sizeof toast_text);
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

/* The focusable widgets of the top layer, as lines for the platform's hidden copy (pf_mirror), sent when they
 * changed. */
static void send_mirror(void) {
    int i, tl = top_layer;
    size_t o = 0;
    char *m = mirror_next;
    m[0] = 0;
    for (i = 0; i < nhits[cur]; i++) {
        hit *t = &hits[cur][i];
        char line[440];
        size_t len;
        int j, dup = 0;
        if (t->layer != tl || !t->focusable || !t->label[0]) continue;
        for (j = 0; j < i && !dup; j++) dup = hits[cur][j].id == t->id;
        if (dup) continue;
        s_fmt(line, sizeof line, "%d %c %s\n", t->id, t->kind == K_SCROLL ? 't' : t->kind == K_FIELD ? 'f' : t->kind == K_BOARD ? 'g' : t->kind == K_SLIDER ? 's' :
              t->check == 2 ? 'C' : t->check == 1 ? 'c' : t->link ? 'l' : 'b', t->label);
        len = strlen(line);
        if (o + len >= MIRROR) break;
        memcpy(m + o, line, len + 1);
        o += len;
    }
    if (strcmp(m, mirror_sent)) { mirror_next = mirror_sent; mirror_sent = m; pf_mirror(m); }
}

/* the top layer's buttons, sliders and board as lines "kind x y w h label", for the tests of the layout */
int ui_layout(char *out, int size) {
    int i;
    size_t o = 0;
    out[0] = 0;
    for (i = 0; i < nhits[cur]; i++) {
        hit *t = &hits[cur][i];
        char line[440];
        size_t len;
        if (t->layer != top_layer || (t->kind != K_BUTTON && t->kind != K_SLIDER && t->kind != K_BOARD)) continue;
        s_fmt(line, sizeof line, "%c %d %d %d %d %s\n", t->kind == K_BOARD ? 'g' : t->kind == K_SLIDER ? 's' : 'b', (int)(t->r.x + 0.5f), (int)(t->r.y + 0.5f), (int)(t->r.w + 0.5f), (int)(t->r.h + 0.5f), t->label);
        len = strlen(line);
        if (o + len + 1 >= (size_t)size) break;
        memcpy(out + o, line, len + 1);
        o += len;
    }
    return (int)o;
}

static int cursor_shape(void);

void ui_end(void) {
    float s = ui_scale();
    hit *f = focus && kbd_focus ? find(focus) : 0;
    int shape;
    last_top = top_layer;
    if (f && f->kind != K_BOARD && f->layer == top_layer) {         /* the ring of a field behind a window is not drawn over the window */
        gx_box b;
        memset(&b, 0, sizeof b);
        b.radius = 11 * s; b.line = 3 * s; b.edge = UI_FOCUS; b.fill = GX_NOFILL;
        gx_rect(f->r.x - 3 * s, f->r.y - 3 * s, f->r.w + 6 * s, f->r.h + 6 * s, &b);
    }
    if (tip_frame && tip_layer != top_layer) tip_frame = 0;
    if (tip_frame) {
        /* the note under the box, or over it near the bottom, kept on the screen */
        float W = gx_w(), H = gx_h(), tw = 300 * s, th = ui_para(tip_text, 0, 0, tw - 24 * s, 13.5f * s, 400, UI_INK, 0) + 18 * s;
        float tx = tip_at.x + tip_at.w / 2 - tw / 2, ty = tip_at.y + tip_at.h + 8 * s;
        gx_box b;
        if (tx < 8 * s) tx = 8 * s;
        if (tx + tw > W - 8 * s) tx = W - 8 * s - tw;
        if (ty + th > H - 8 * s) ty = tip_at.y - th - 8 * s;
        memset(&b, 0, sizeof b);
        b.color = 0x0c0e11; b.alpha = 0.96f; b.radius = 8 * s; b.line = 1 * s; b.edge = UI_LINE;
        gx_rect(tx, ty, tw, th, &b);
        ui_para(tip_text, tx + 12 * s, ty + 9 * s, tw - 24 * s, 13.5f * s, 400, UI_INK, 1);
        tip_frame = 0;
    }
    if (toast_text[0] && pf_now_ms() < toast_until) {
        float W = gx_w(), H = gx_h(), tw = gx_measure(toast_text, 15 * s, 400) + 28 * s;
        gx_box b;
        if (tw > W - 24 * s) tw = W - 24 * s;
        memset(&b, 0, sizeof b);
        b.color = toast_good ? 0x1f3a2d : 0x3a2321; b.radius = 10 * s; b.line = 1 * s; b.edge = toast_good ? 0x2f6b4f : 0x6d3530;
        gx_rect((W - tw) / 2, H - 64 * s, tw, 40 * s, &b);
        gx_clip((W - tw) / 2 + 6 * s, H - 64 * s, tw - 12 * s, 40 * s);
        gx_text(toast_text, W / 2, H - 44 * s, 15 * s, 400, toast_good ? 0xd7f7e6 : 0xffe1dc, 1, GX_CENTER);
        gx_unclip();
    } else toast_text[0] = 0;
    shape = cursor_shape();
    if (shape != cursor_now) { cursor_now = shape; pf_cursor(shape); }
    send_mirror();
    if (moving) pf_redraw();
}

int ui_focused(void) { return focus; }
int ui_board_has_focus(void) { hit *f = focus ? find(focus) : 0; return f && f->kind == K_BOARD; }
int ui_typing(void) { return field_on != 0; }

static void field_close(void) {
    if (field_on) pf_text_end();
    field_on = 0; field_id = 0;
}
void ui_unfocus_field(void) { field_close(); }

static void field_open(hit *t) {
    ui_field_t *f = t->field;
    if (field_on == f && field_id == t->id) return;
    field_on = f; field_id = t->id;
    pf_text_begin(f->text, f->kind, f->max ? f->max : UI_FIELD_MAX - 1, t->label, (int)t->r.x, (int)t->r.y, (int)t->r.w, (int)t->r.h);
}

/* a widget reached with the keys, inside a list that scrolls: the list scrolls to show it */
static void show(hit *t) {
    int k;
    float top, bot;
    if (!t || !t->scroll) return;
    k = t->scroll - 1;
    top = scrolls[k].top; bot = top + scrolls[k].h;
    if (t->r.y < top) put(k, scrolls[k].y - (top - t->r.y + 8));
    else if (t->r.y + t->r.h > bot) put(k, scrolls[k].y + t->r.y + t->r.h - bot + 8);
}

static void set_focus(hit *t, int by_key, int speak) {
    focus = t ? t->id : 0;
    kbd_focus = by_key;
    if (t && t->kind == K_FIELD) field_open(t); else field_close();
    if (t && by_key) { show(t); if (speak) pf_say(t->label[0] ? t->label : ""); }
    pf_redraw();
}

void ui_focus(int id) { set_focus(id ? find(id) : 0, 1, 1); }
void ui_focus_quiet(int id) { set_focus(id ? find(id) : 0, 1, 0); }

void ui_mirror(int id, int press) {
    hit *t = find(id);
    if (!t) return;
    if (!press || t->kind == K_FIELD || t->kind == K_BOARD) { set_focus(t, 1, 0); return; }
    if (t->kind == K_BUTTON) activated = id;
    pf_redraw();
}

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
    int i, o = cur, tl = 0;
    for (i = 0; i < nhits[o]; i++) if (hits[o][i].layer > tl) tl = hits[o][i].layer;
    for (i = nhits[o] - 1; i >= 0; i--) {
        hit *t = &hits[o][i];
        if (t->layer == tl && t->kind == K_SCROLL && x >= t->r.x && y >= t->r.y && x < t->r.x + t->r.w && y < t->r.y + t->r.h) return t;
    }
    return 0;
}

static void slide_to(hit *t, float x) {
    float s = ui_scale(), r = 10 * s, u = (x - t->r.x - r) / (t->r.w - 2 * r);
    int v;
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    v = t->min + (int)(u * (t->max - t->min) + 0.5f);
    if (v != *t->value) { *t->value = v; slid = t->id; }
    pf_redraw();
}

/* the scroll bar whose box holds the point, in the top layer of the last frame: its area, and 1 when the point is on the
 * bar itself and not only on the strip beside it */
static int bar_at(float x, float y, int *on_thumb) {
    int i, o = cur, tl = 0, k;
    for (i = 0; i < nhits[o]; i++) if (hits[o][i].layer > tl) tl = hits[o][i].layer;
    for (k = 0; k < SCROLLS; k++) {
        ui_rect t, z;
        if (!scrolls[k].id || scrolls[k].seen != frame_no || scrolls[k].layer != tl || !bar_box(k, &t, &z) || !point_in(z, x, y)) continue;
        t.x = z.x; t.w = z.w;
        *on_thumb = point_in(t, x, y);
        return k + 1;
    }
    return 0;
}
static void bar_to(int k, float y) {
    ui_rect t, z;
    float range, to;
    if (!bar_box(k, &t, &z)) return;
    range = scrolls[k].h - 4 * ui_scale() - t.h;
    to = range > 0 ? (y - bar_grab - (scrolls[k].top + 2 * ui_scale())) / range * scrolls[k].max : 0;
    put(k, to);
    pf_redraw();
}

static int pointer_inner(int kind, float x, float y, int id, int touch, int mods) {
    hit *t;
    point_x = x; point_y = y;
    if (bar_drag) {
        if (kind == PN_MOVE || kind == PN_UP) bar_to(bar_drag - 1, y);
        if (kind == PN_UP || kind == PN_CANCEL || kind == PN_LEAVE) bar_drag = 0;
        pf_redraw();
        return 1;
    }
    if (board_down && board_fn) {
        board_fn(kind, x, y, id, touch, mods);
        if (kind == PN_UP || kind == PN_CANCEL) { board_down = 0; pressed = 0; }
        pf_redraw();
        return 1;
    }
    if (slide) {
        if (kind == PN_MOVE || kind == PN_UP) slide_to(slide, x);
        if (kind == PN_UP || kind == PN_CANCEL) slide = 0;
        pf_redraw();
        return 1;
    }
    if (kind == PN_DOWN) {
        hit *sc = scroll_under(x, y);
        int thumb = 0, bk = bar_at(x, y, &thumb);
        t = under(x, y);
        if (bk && (thumb || !t)) {
            /* the scroll bar: taking hold of it moves the page, and a press beside it brings it there first */
            ui_rect bt, bz;
            bar_drag = bk;
            halt(bk - 1);
            bar_box(bk - 1, &bt, &bz);
            bar_grab = thumb ? y - bt.y : bt.h / 2;
            if (!thumb) bar_to(bk - 1, y);
            pressed = 0;
            pf_redraw();
            return 1;
        }
        /* A press on an area that is moving stops it, and is no click on what is under it. */
        caught = 0;
        if (sc) {
            int k = scroll_slot(sc->id);
            if (scrolls[k].vy != 0 || scrolls[k].ease == 1) { halt(k); caught = 1; }
        }
        pressed = t && !caught ? t->id : 0; press_touch = touch || pf_has(PF_SCROLL_BY_HAND);
        press_y = y; dragging = 0;
        down = 1; press_id = id; nsamp = 0; sample(pf_now_ms(), y);
        press_scroll = sc ? scroll_slot(sc->id) + 1 : 0;
        press_sy = sc ? scrolls[press_scroll - 1].y : 0;
        if (caught) { pf_redraw(); return 1; }
        if (t && t->kind == K_BOARD && t->board) {
            press_scroll = 0;
            board_fn = t->board; board_down = 1;
            if (focus != t->id) { focus = t->id; kbd_focus = 0; field_close(); }
            t->board(kind, x, y, id, touch, mods);
        } else if (t && t->kind == K_SLIDER) {
            press_scroll = 0;
            slide = t; pressed = 0;
            if (focus != t->id) { focus = t->id; kbd_focus = 0; field_close(); }
            slide_to(t, x);
        } else if (!t || t->kind != K_FIELD) { if (field_on) field_close(); kbd_focus = 0; }
        pf_redraw();
        return t != 0;
    }
    if (kind == PN_MOVE) {
        int h;
        if (down && press_scroll && press_touch && id == press_id) {
            sample(pf_now_ms(), y);
            if (!dragging && (y - press_y > 8 || press_y - y > 8)) dragging = 1;
            if (dragging) {
                put(press_scroll - 1, press_sy - (y - press_y));
                pf_redraw();
                return 1;
            }
        }
        t = under(x, y);
        h = t ? t->id : 0;
        if (!t || t->kind != K_BOARD) board_cursor = PF_CUR_DEFAULT;
        if (t && t->kind == K_BOARD && t->board && !pressed) { t->board(kind, x, y, id, touch, mods); pf_redraw(); }
        else if (hovered && (!t || t->id != hovered)) {
            hit *old = find(hovered);
            if (old && old->kind == K_BOARD && old->board) old->board(PN_LEAVE, x, y, id, touch, mods);
        }
        if (h != hovered) { hovered = h; pf_redraw(); }
        return t != 0;
    }
    if (kind == PN_UP) {
        t = under(x, y);
        if (t && pressed == t->id && !dragging) {
            if (t->kind == K_BUTTON) { activated = t->id; if (focus != t->id) { focus = 0; kbd_focus = 0; } }
            else if (t->kind == K_FIELD) set_focus(t, 0, 0);
        }
        if (dragging && press_scroll && down && id == press_id) {
            /* The content goes on with the speed it had, unless the finger rested before it let go. */
            double now = pf_now_ms();
            float v;
            if (y != samp[nsamp - 1].y) sample(now, y);
            v = release_speed(now);
            if (fabs(v) >= START_SPEED) {
                scrolls[press_scroll - 1].vy = v;
                motion_start();
            }
        }
        pressed = 0; dragging = 0; press_scroll = 0; down = 0;
        pf_redraw();
        return t != 0;
    }
    if (kind == PN_CANCEL || kind == PN_LEAVE) {
        if (kind == PN_LEAVE) {
            hit *old = hovered ? find(hovered) : 0;
            point_x = -1; point_y = -1;
            if (old && old->kind == K_BOARD && old->board) old->board(PN_LEAVE, x, y, id, touch, mods);
            hovered = 0;
        }
        if (kind == PN_CANCEL) { pressed = 0; dragging = 0; press_scroll = 0; down = 0; }
        pf_redraw();
    }
    return 0;
}

/* The pointer's shape. A game says what it wants over its board (ui_cursor) and the rest follows the widgets: the pointing
 * hand over what is pressed (a button, a link or a check box), which a platform may draw as the arrow, the I-beam over a
 * text field, the open hand over what can be dragged, which are a slider, a scroll bar and, where the pointer has no
 * wheel, the scroll areas, and the closed hand while one is dragged. The arrow is for everything else. */
static int cursor_shape(void) {
    hit *hv = hovered ? find(hovered) : 0;
    int thumb = 0;
    if (bar_drag || slide || (dragging && press_scroll)) return PF_CUR_GRABBING;
    if (point_x >= 0 && bar_at(point_x, point_y, &thumb) && thumb) return PF_CUR_GRAB;
    if (hv && hv->layer == top_layer) {
        if (hv->kind == K_BOARD) return board_cursor;
        if (hv->kind == K_FIELD) return PF_CUR_TEXT;
        if (hv->kind == K_SLIDER) return PF_CUR_GRAB;
        if (hv->kind == K_BUTTON) return PF_CUR_POINTER;
        return PF_CUR_DEFAULT;
    }
    if (hv) return PF_CUR_DEFAULT;
    if (pf_has(PF_SCROLL_BY_HAND) && point_x >= 0) {
        hit *sc = scroll_under(point_x, point_y);
        if (sc && scrolls[scroll_slot(sc->id)].max > 0) return PF_CUR_GRAB;
    }
    return PF_CUR_DEFAULT;
}

int ui_pointer(int kind, float x, float y, int id, int touch, int mods) {
    int used = pointer_inner(kind, x, y, id, touch, mods), shape = cursor_shape();
    if (shape != cursor_now) { cursor_now = shape; pf_cursor(shape); }
    return used;
}

/* The wheel. A device that sends exact distances, such as a trackpad, moves the area by each distance as it comes. A wheel that
 * sends one step at a time moves it in eased steps that add up while the wheel turns. */
int ui_wheel(float x, float y, float dx, float dy) {
    hit *t = scroll_under(x, y);
    int k;
    (void)dx;
    if (!t) return 0;
    k = scroll_slot(t->id);
    if (dy == 0) return 1;
    if (fabs(dy) < PRECISE) {
        float was = scrolls[k].y;
        scrolls[k].vy = 0;
        scrolls[k].y = clampy(k, scrolls[k].y + dy);
        if (scrolls[k].ease) { scrolls[k].tgt = clampy(k, scrolls[k].tgt + dy); note_pos(k, scrolls[k].tgt); }
        else note_pos(k, scrolls[k].y);
        if (scrolls[k].y != was) pf_redraw();
    } else glide(k, (scrolls[k].ease == 1 ? scrolls[k].tgt : scrolls[k].y) + dy);
    return 1;
}

/* On a platform with no wheel (PF_SCROLL_BY_HAND) the keys that scroll move the area under the pointer. 1 when used. */
static int scroll_keys(int key, int mods, int intext) {
    hit *t;
    if (!pf_has(PF_SCROLL_BY_HAND) || intext || (mods & (PN_CTRL | PN_ALT | PN_CMD))) return 0;
    if (key < PN_K_UP || key > PN_K_END) return 0;
    t = scroll_under(point_x, point_y);
    return t ? ui_scroll_key(t->id, key, 40 * ui_scale()) : 0;
}

int ui_key(int key, int mods, int intext) {
    hit *f = focus ? find(focus) : 0;
    if (key == PN_K_TAB) {
        int i, o = cur, tl = 0, n = 0, at = -1, list[HITS];
        for (i = 0; i < nhits[o]; i++) if (hits[o][i].layer > tl) tl = hits[o][i].layer;
        for (i = 0; i < nhits[o]; i++) if (hits[o][i].layer == tl && hits[o][i].focusable) { if (hits[o][i].id == focus) at = n; list[n++] = i; }
        if (!n) return 1;
        at = at < 0 ? (mods & PN_SHIFT ? n - 1 : 0) : (at + (mods & PN_SHIFT ? n - 1 : 1)) % n;
        set_focus(&hits[o][list[at]], 1, 1);
        return 1;
    }
    if (key == PN_K_ESC) {
        if (field_on) { field_close(); kbd_focus = 1; pf_redraw(); return 1; }
        if (last_top > 0) { escaped = 1; pf_redraw(); return 1; }
        return 0;
    }
    if (field_on && !intext && !pf_has(PF_TEXT)) {
        /* a platform without native text entry: the core edits the field by the keys it is given */
        int n = (int)strlen(field_on->text), max = field_on->max ? field_on->max : UI_FIELD_MAX - 1, c = field_on->caret;
        if (c > n) c = n;
        if (key >= 32 && key < 127 && !(mods & (PN_CTRL | PN_CMD | PN_ALT))) {
            if (n < max && n < UI_FIELD_MAX - 1) { memmove(field_on->text + c + 1, field_on->text + c, (size_t)(n - c) + 1); field_on->text[c] = (char)key; c++; }
        } else if (key == PN_K_BACK) { if (c > 0) { memmove(field_on->text + c - 1, field_on->text + c, (size_t)(n - c) + 1); c--; } }
        else if (key == PN_K_DEL) { if (c < n) memmove(field_on->text + c, field_on->text + c + 1, (size_t)(n - c)); }
        else if (key == PN_K_LEFT) { if (c > 0) c--; }
        else if (key == PN_K_RIGHT) { if (c < n) c++; }
        else if (key == PN_K_HOME) c = 0;
        else if (key == PN_K_END) c = n;
        else if (key == PN_K_ENTER) { field_enter = 1; pf_redraw(); return 1; }
        else return 0;
        field_on->caret = c;
        pf_redraw();
        return 1;
    }
    if (f && f->kind == K_FIELD && intext) {
        if (key == PN_K_ENTER) { field_enter = 1; pf_redraw(); return 1; }
        return 0;               /* the platform's input takes the rest */
    }
    if (f && f->kind == K_SLIDER && f->value) {
        int step = mods & PN_SHIFT ? 5 : 1, v = *f->value;
        if (key == PN_K_LEFT || key == PN_K_DOWN) v -= step;
        else if (key == PN_K_RIGHT || key == PN_K_UP) v += step;
        else if (key == PN_K_HOME) v = f->min;
        else if (key == PN_K_END) v = f->max;
        else return 0;
        if (v < f->min) v = f->min;
        if (v > f->max) v = f->max;
        if (v != *f->value) { *f->value = v; slid = f->id; }
        pf_redraw();
        return 1;
    }
    if (f && f->kind == K_BUTTON && kbd_focus && (key == PN_K_ENTER || key == ' ')) { activated = f->id; pf_redraw(); return 1; }
    if (f && f->kind == K_FIELD && !intext && (key == PN_K_ENTER || key == ' ')) { field_open(f); return 1; }
    return scroll_keys(key, mods, intext);
}

void ui_text_input(const char *value, int caret) {
    if (!field_on) return;
    s_cpy(field_on->text, value, UI_FIELD_MAX);
    if (field_on->max && (int)strlen(field_on->text) > field_on->max) field_on->text[field_on->max] = 0;
    field_on->caret = caret < 0 ? 0 : caret > (int)strlen(field_on->text) ? (int)strlen(field_on->text) : caret;
    pf_redraw();
}
