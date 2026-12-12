/* ParlorNet Play's core: Cannon Fire (cannonfire/1, docs/types/cannonfire-1.md in the server's repository). The
 * landscape side-on, the tanks on it in their seats' colors with their hit points, and the wind at the top left.
 * On your turn you set the angle and the power with the arrow keys on the board (Shift for steps of 5), by
 * dragging from your tank (the direction is the angle and the length the power), or with the sliders beside the
 * board, and fire with Fire. Space and Enter fire too, but only once you set the aim during this turn. Before the
 * shot you may drive left or right, as far as the distance says; the marks on the board show where each way ends.
 *
 * Every flight comes from the server's events (FIRE, TRJ, HIT or OUT, then DMG, ZCH, FALL, DIE): the shell follows
 * the path the server sent and the crater opens where it says. Nothing is worked out here. */
#include <math.h>
#include <string.h>
#include "platform.h"
#include "gfx.h"
#include "text.h"
#include "str.h"
#include "game.h"

#define SKY 8.0f                /* sky above the highest ground */
#define BOTM 2.0f               /* below height 0 */
#define TD 4.0f                 /* the landscape's depth */
#define TZ (TD * 0.55f)         /* the height of the tanks' middle above the board */
#define MAXW 256
#define TANKS 8
#define QUEUE 24
static const unsigned SEAT[TANKS] = {0xe0574f, 0x4a90d9, 0xe8b33a, 0x5cb85c, 0xa36bd1, 0x2bb5a5, 0xee8a3c, 0xef7fb2};
#define GRASS 0x79b04d
#define DIRT 0x7b5434
#define ROCK 0x3a3633
#define WRECK 0x4a4d52
#define SHELL 0x22252a
#define FIRE_C 0xffb347
#define INKC 0xe9eef3
#define DIM 0x9aa6b2
#define HINT 0xf3c56b

typedef struct {
    float h[MAXW];
    int tank_x[TANKS], tank_hp[TANKS], has_tank[TANKS], aim[TANKS][2], moves[TANKS], gone[TANKS];
    int wind, turn, budget, moved, hit[2], has_hit;
} model_t;

typedef struct {
    int kind;                   /* 1 a shot, 2 a drive, 3 events to apply */
    int seat, a, p, from, to, left;
    float pts[64][2];
    int npts, has_hit, out;
    float hit[3];
    char after[12][64];
    int nafter;
    /* while shown */
    double t0, turn_ms, fly, boom, dur;
    float path[70][2];
    int npath, burst;
    int from_aim[2];
} step_t;

static struct {
    int w, hm, have;
    model_t srv, disp;
    int fresh, version;
    step_t queue[QUEUE];
    int nq, building;           /* building: the index of the shot being read, or -1 */
    step_t cur;
    int has_cur;
    int aim[2], aim_seat, touched, dragging, busy, dist;
    struct { int ok, to; } prev[2];
    char prev_for[64];
    int prev_gen;
    double falls_t0[TANKS], flash[TANKS];
    float falls_from[TANKS];
    float heights[MAXW];
    char terrain_key[24];
    double last_now;
} C;

static float ease(float t) { return t < 0 ? 0 : t > 1 ? 1 : 1 - (1 - t) * (1 - t) * (1 - t); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float GY(void) { return C.hm + SKY; }
static float K(void) { return clampf(C.w / 48.0f, 1.4f, 3.2f); }      /* tanks grow on wide arenas, to stay in sight */
static float KL(void) { return clampf(C.w / 40.0f, 1.6f, 4.5f); }     /* and labels, to stay readable */
static int me(void) { return tb_seat(); }
static int alive(const model_t *m, int s) { return s >= 0 && s < TANKS && m->has_tank[s] && m->tank_hp[s] > 0 && !m->gone[s]; }
static int mine(void) { return tb_my_turn() && C.have && alive(&C.srv, me()); }
static float ground(const model_t *m, int x) { return m->h[clampi(x, 0, C.w - 1)]; }

static void cf_open(void) { memset(&C, 0, sizeof C); C.w = 72; C.hm = 63; C.building = -1; C.aim_seat = -1; }
static void cf_close(void) { C.nq = 0; C.has_cur = 0; }

static void decode(const char *chars, int at, float *h) {
    int i;
    for (i = 0; chars[i]; i++) if (at + i >= 0 && at + i < MAXW) h[at + i] = (float)(chars[i] - 0x30);
}

/* ---- where each drive would end, from the server (CHK) ----------------------------------------------------- */
static int max_cols(void) { int m = (C.have ? C.srv.budget : 70) + 9; m /= 10; return m < 1 ? 1 : m; }
static int drive_cols(void) { return C.dist >= max_cols() ? 999 : clampi(C.dist, 1, 999); }
static void on_prev(void *ctx, const pn_reply *r) {
    int v = UNGEN(ctx), gen = v >> 1, d = v & 1;
    s_words w;
    char info[100];
    if (gen != C.prev_gen) return;
    pn_field(r->final, 1, info, sizeof info);
    s_split_sp(&w, info);
    /* OK, then "from x to y used u of b" as one field */
    C.prev[d].ok = pn_ok(r) && s_eq(s_word(&w, 0), "from") && s_eq(s_word(&w, 2), "to");
    C.prev[d].to = C.prev[d].ok ? (int)s_num(s_word(&w, 3)) : 0;
    tb_redraw();
}
static void check_drive(void) {
    char key[64], tok[24];
    int s = me();
    if (!mine() || C.srv.moved || !C.srv.moves[s]) { C.prev[0].ok = C.prev[1].ok = 0; C.prev_for[0] = 0; return; }
    s_fmt(key, sizeof key, "%d:%d:%d:%d", C.srv.tank_x[s], drive_cols(), C.srv.moves[s], C.version);
    if (s_eq(key, C.prev_for)) return;
    s_cpy(C.prev_for, key, sizeof C.prev_for);
    C.prev_gen++;
    C.prev[0].ok = C.prev[1].ok = 0;
    s_fmt(tok, sizeof tok, "MOVE L %d", drive_cols()); tb_chk(tok, on_prev, GEN(C.prev_gen << 1));
    s_fmt(tok, sizeof tok, "MOVE R %d", drive_cols()); tb_chk(tok, on_prev, GEN((C.prev_gen << 1) | 1));
}

/* ---- the view ------------------------------------------------------------------------------------------- */
static void cf_view(int n, const char **lines) {
    model_t m;
    int i, any = 0, s;
    memset(&m, 0, sizeof m);
    m.turn = -1;
    for (i = 0; i < n; i++) {
        s_words w;
        const char *t;
        int k;
        s_split(&w, lines[i]);
        t = s_word(&w, 0);
        k = (int)s_num(s_word(&w, 1));
        if (s_eq(t, "ARN")) { C.w = clampi((int)s_num(s_word(&w, 1)), 4, MAXW); C.hm = (int)s_num(s_word(&w, 2)); }
        else if (s_eq(t, "Z")) { any = 1; decode(s_word(&w, 2), k, m.h); }
        else if (s_eq(t, "K") && k >= 0 && k < TANKS) { m.has_tank[k] = 1; m.tank_x[k] = (int)s_num(s_word(&w, 2)); m.tank_hp[k] = (int)s_num(s_word(&w, 3)); }
        else if (s_eq(t, "A") && k >= 0 && k < TANKS) { m.aim[k][0] = (int)s_num(s_word(&w, 2)); m.aim[k][1] = (int)s_num(s_word(&w, 3)); }
        else if (s_eq(t, "L") && k >= 0 && k < TANKS) m.moves[k] = (int)s_num(s_word(&w, 2));
        else if (s_eq(t, "N")) m.wind = k;
        else if (s_eq(t, "H")) { m.has_hit = 1; m.hit[0] = k; m.hit[1] = (int)s_num(s_word(&w, 2)); }
        else if (s_eq(t, "W")) m.turn = k;
        else if (s_eq(t, "B")) { m.budget = k; m.moved = s_eq(s_word(&w, 2), "1"); }
        else if (s_eq(t, "G")) { int j; for (j = 1; j < w.n; j++) { int g = (int)s_num(w.w[j]); if (g >= 0 && g < TANKS) m.gone[g] = 1; } }
    }
    if (!any) return;               /* before the game starts there is no landscape */
    C.srv = m;
    C.have = 1;
    C.fresh = 1;
    if (!C.has_cur && !C.nq) { C.disp = C.srv; C.version++; }
    s = me();
    if (s >= 0 && s < TANKS && (!C.touched || C.aim_seat != s)) { C.aim[0] = m.aim[s][0]; C.aim[1] = m.aim[s][1]; C.aim_seat = s; }
    if (!mine()) C.touched = 0;
    if (!C.dist && m.budget) C.dist = max_cols();
    check_drive();
}

/* ---- the events: what the server says happened, shown in order ------------------------------------------ */
static step_t *push(int kind) {
    step_t *st;
    if (C.nq == QUEUE) return 0;
    st = &C.queue[C.nq++];
    memset(st, 0, sizeof *st);
    st->kind = kind; st->out = -1;
    return st;
}
static void cf_event(const char *text, int quiet) {
    s_words w;
    const char *k;
    step_t *b = C.building >= 0 && C.building < C.nq ? &C.queue[C.building] : 0;
    if (quiet || !tb_motion() || !C.have) return;   /* the view says it all */
    s_split(&w, text);
    k = s_word(&w, 0);
    if (s_eq(k, "FIRE")) {
        step_t *st = push(1);
        if (!st) return;
        st->seat = (int)s_num(s_word(&w, 1)); st->a = (int)s_num(s_word(&w, 2)); st->p = (int)s_num(s_word(&w, 3));
        C.building = C.nq - 1; C.fresh = 0;
    } else if (s_eq(k, "TRJ") && b) {
        int i;
        for (i = 1; i + 1 < w.n && b->npts < 64; i += 2) { b->pts[b->npts][0] = (float)s_num(w.w[i]); b->pts[b->npts][1] = (float)s_num(w.w[i + 1]); b->npts++; }
    } else if (s_eq(k, "HIT") && b) { b->has_hit = 1; b->hit[0] = (float)s_num(s_word(&w, 1)); b->hit[1] = (float)s_num(s_word(&w, 2)); b->hit[2] = (float)s_num(s_word(&w, 3)); }
    else if (s_eq(k, "OUT") && b) b->out = (int)s_num(s_word(&w, 1));
    else if (s_eq(k, "MOVE")) {
        step_t *st = push(2);
        C.building = -1; C.fresh = 0;
        if (!st) return;
        st->seat = (int)s_num(s_word(&w, 1)); st->from = (int)s_num(s_word(&w, 2)); st->to = (int)s_num(s_word(&w, 3)); st->left = (int)s_num(s_word(&w, 5));
    } else if (s_eq(k, "DMG") || s_eq(k, "ZCH") || s_eq(k, "FALL") || s_eq(k, "DIE") || s_eq(k, "N") || s_eq(k, "GONE")) {
        if (b) { if (b->nafter < 12) s_cpy(b->after[b->nafter++], text, 64); }
        else {
            step_t *st = push(3);
            C.fresh = 0;
            if (st) s_cpy(st->after[st->nafter++], text, 64);
        }
    } else if (s_eq(k, "NEXT") || s_eq(k, "END")) C.building = -1;
    tb_redraw();
}
static void apply(const char *text, double now) {
    s_words w;
    const char *k;
    int s;
    s_split(&w, text);
    k = s_word(&w, 0);
    s = (int)s_num(s_word(&w, 1));
    if (s_eq(k, "DMG") && s >= 0 && s < TANKS) { C.disp.tank_hp[s] = (int)s_num(s_word(&w, 2)); C.flash[s] = now; }
    else if (s_eq(k, "ZCH")) { decode(s_word(&w, 2), s, C.disp.h); C.version++; }
    else if (s_eq(k, "FALL") && s >= 0 && s < TANKS) { C.disp.tank_x[s] = (int)s_num(s_word(&w, 2)); C.disp.tank_hp[s] = (int)s_num(s_word(&w, 3)); }
    else if (s_eq(k, "DIE") && s >= 0 && s < TANKS) C.disp.tank_hp[s] = 0;
    else if (s_eq(k, "N")) C.disp.wind = s;
    else if (s_eq(k, "GONE") && s >= 0 && s < TANKS) C.disp.gone[s] = 1;
}
static void begin(step_t *st, double now) {
    st->t0 = now;
    if (st->kind == 1) {
        int i;
        float len = 0;
        int t = clampi(C.disp.tank_x[st->seat], 0, C.w - 1);
        st->npath = 0;
        st->path[st->npath][0] = t + 0.5f; st->path[st->npath][1] = ground(&C.disp, t) + 2; st->npath++;
        for (i = 0; i < st->npts && st->npath < 68; i++) { st->path[st->npath][0] = st->pts[i][0] + 0.5f; st->path[st->npath][1] = st->pts[i][1] > 0 ? st->pts[i][1] : 0; st->npath++; }
        if (st->has_hit) { st->path[st->npath][0] = st->hit[0] + 0.5f; st->path[st->npath][1] = st->hit[1]; st->npath++; }
        else if (st->out >= 0) { st->path[st->npath][0] = st->out == 0 ? -2.0f : C.w + 2.0f; st->path[st->npath][1] = st->path[st->npath - 1][1]; st->npath++; }
        for (i = 1; i < st->npath; i++) {
            float dx = st->path[i][0] - st->path[i - 1][0], dy = st->path[i][1] - st->path[i - 1][1];
            len += (float)sqrt(dx * dx + dy * dy);
        }
        st->turn_ms = 260; st->fly = clampf(380 + len * 16, 520, 2100); st->boom = st->has_hit ? 650 : 120;
        st->from_aim[0] = C.disp.aim[st->seat][0] ? C.disp.aim[st->seat][0] : 90; st->from_aim[1] = C.disp.aim[st->seat][1];
        st->dur = st->turn_ms + st->fly + st->boom;
        tb_sound(PF_SND_PLACE);
    } else if (st->kind == 2) st->dur = clampf((float)(st->to - st->from < 0 ? st->from - st->to : st->to - st->from) * 140, 250, 1400);
    else st->dur = 0;
}
static void burst(step_t *st, double now) {
    /* the crater, the damage and the falls, as the server said, when the shell bursts */
    float before[TANKS];
    int i;
    for (i = 0; i < TANKS; i++) before[i] = C.disp.has_tank[i] ? ground(&C.disp, C.disp.tank_x[i]) : 0;
    for (i = 0; i < st->nafter; i++) apply(st->after[i], now);
    for (i = 0; i < st->nafter; i++) if (s_starts(st->after[i], "FALL ")) {
        int s = (int)s_num(st->after[i] + 5);
        if (s >= 0 && s < TANKS) { C.falls_from[s] = before[s]; C.falls_t0[s] = now; }
    }
    C.disp.has_hit = st->has_hit;
    if (st->has_hit) { C.disp.hit[0] = (int)st->hit[0]; C.disp.hit[1] = (int)st->hit[1]; tb_sound(PF_SND_DICE); }
    st->burst = 1;
}
static void finish(step_t *st, double now) {
    int i;
    if (st->kind == 1) {
        if (!st->burst) burst(st, now);
        C.disp.aim[st->seat][0] = st->a; C.disp.aim[st->seat][1] = st->p;
    } else if (st->kind == 2) { C.disp.tank_x[st->seat] = st->to; C.disp.moves[st->seat] = st->left; }
    else for (i = 0; i < st->nafter; i++) apply(st->after[i], now);
}
/* moves the queue on to the time now; 1 while something is still shown */
static int advance(double now) {
    int i;
    C.last_now = now;
    for (;;) {
        if (!C.has_cur) {
            if (!C.nq) {
                if (C.fresh && C.have && memcmp(&C.disp, &C.srv, sizeof C.disp)) { C.disp = C.srv; C.version++; }
                for (i = 0; i < TANKS; i++) if (C.falls_t0[i] || C.flash[i]) return 1;
                return C.dragging;
            }
            C.cur = C.queue[0];
            memmove(C.queue, C.queue + 1, sizeof C.queue[0] * (C.nq - 1));
            C.nq--;
            if (C.building >= 0) C.building--;
            C.has_cur = 1;
            begin(&C.cur, now);
        }
        if (C.cur.kind == 1 && !C.cur.burst && now - C.cur.t0 >= C.cur.turn_ms + C.cur.fly) burst(&C.cur, now);
        if (now - C.cur.t0 < C.cur.dur) return 1;
        finish(&C.cur, now);
        C.has_cur = 0;
    }
}

/* ---- aiming, driving, firing -------------------------------------------------------------------------- */
static void say_aim(void) { char m[48]; s_fmt(m, sizeof m, "Angle %d, power %d", C.aim[0], C.aim[1]); tb_say(m); }
static void set_aim(int a, int p, int quiet) {
    C.aim[0] = clampi(a, 0, 180); C.aim[1] = clampi(p, 0, 100);
    C.touched = 1;
    if (!quiet) say_aim();
    tb_redraw();
}
static void fired(const char *final) { (void)final; C.busy = 0; C.touched = 0; }
static void fire(void) {
    char tok[24];
    if (!mine() || C.busy) return;
    C.busy = 1;
    s_fmt(tok, sizeof tok, "FIRE %d %d", C.aim[0], C.aim[1]);
    tb_mov(tok, fired);
}
static void driven(const char *final) { (void)final; C.busy = 0; C.prev_for[0] = 0; }
static void drive(char dir) {
    char tok[24];
    if (!mine() || C.busy) return;
    if (C.srv.moved) { tb_toast("You have already driven this turn. Fire now.", 0); return; }
    if (!C.srv.moves[me()]) { tb_toast("No drives are left this game.", 0); return; }
    C.busy = 1;
    s_fmt(tok, sizeof tok, "MOVE %c %d", dir, drive_cols());
    tb_mov(tok, driven);
}

/* ---- input -------------------------------------------------------------------------------------------- */
static void muzzle(const model_t *m, int s, float *x, float *y) { *x = m->tank_x[s] + 0.5f; *y = GY() - ground(m, m->tank_x[s]) - 1.15f * K(); }
static void fire_button(float *x, float *y, float *w, float *h) { float k = KL(); *x = C.w - 3.4f * k; *y = 3.4f * k; *w = 5.6f * k; *h = 1.9f * k; }
static void cf_pointer(int kind, float px, float py, int id, int touch, int mods) {
    float qx, qy, bx, by, fx, fy, fw, fh;
    (void)id; (void)touch; (void)mods;
    if (!C.have || !mine()) { C.dragging = 0; tb_cursor(PF_CUR_DEFAULT); return; }
    tb_at(px, py, TZ, &qx, &qy);
    tb_at(px, py, TD + 0.3f, &bx, &by);
    fire_button(&fx, &fy, &fw, &fh);
    if (kind == PN_DOWN) {
        if (fabs(bx - fx) <= fw / 2 && fabs(by - fy) <= fh / 2) { fire(); return; }
        C.dragging = 1;
    }
    if ((kind == PN_DOWN || kind == PN_MOVE) && C.dragging) {
        float mx, my, dx, dy, a;
        muzzle(&C.disp, me(), &mx, &my);
        dx = qx - mx; dy = my - qy;
        a = (float)(atan2(dy, dx) * 180 / 3.14159265);
        if (dy < 0) a = dx >= 0 ? 0 : 180;
        set_aim((int)floor(a + 0.5f), (int)floor((float)sqrt(dx * dx + dy * dy) * 100 / clampf(C.w * 0.35f, 18, 32) + 0.5f), 1);
    }
    if (kind == PN_UP || kind == PN_LEAVE || kind == PN_CANCEL) {
        if (C.dragging) say_aim();
        C.dragging = 0;
    }
    /* the crosshair over the board while it is your turn to aim, and the arrow over Fire */
    tb_cursor(kind == PN_LEAVE || kind == PN_CANCEL || (fabs(bx - fx) <= fw / 2 && fabs(by - fy) <= fh / 2 && !C.dragging) ? PF_CUR_DEFAULT : PF_CUR_AIM);
}
static int cf_key(int key, int mods) {
    int step = mods & PN_SHIFT ? 5 : 1;
    if (!mine()) return 0;
    switch (key) {
    case PN_K_LEFT: set_aim(C.aim[0] + step, C.aim[1], 0); return 1;
    case PN_K_RIGHT: set_aim(C.aim[0] - step, C.aim[1], 0); return 1;
    case PN_K_UP: set_aim(C.aim[0], C.aim[1] + step, 0); return 1;
    case PN_K_DOWN: set_aim(C.aim[0], C.aim[1] - step, 0); return 1;
    case PN_K_PGUP: set_aim(C.aim[0], C.aim[1] + 10, 0); return 1;
    case PN_K_PGDN: set_aim(C.aim[0], C.aim[1] - 10, 0); return 1;
    /* Space and Enter fire only after the aim was set during this turn, so a stray press at the start of a turn
     * fires nothing. The Fire button fires the aim as it stands. */
    case ' ': case PN_K_ENTER:
        if (C.touched) fire(); else tb_say("Set the aim with the arrow keys first, then press Space or Enter to fire.");
        return 1;
    case 'a': case 'A': case '[': drive('L'); return 1;
    case 'd': case 'D': case ']': drive('R'); return 1;
    }
    return 0;
}

/* ---- the actions beside the board ---------------------------------------------------------------------- */
enum { A_FIRE = 1, A_ANGLE, A_POWER, A_LEFT, A_RIGHT, A_DIST };
static void wind_text(int w, char *out, int size) {
    if (!w) s_cpy(out, "No wind", size);
    else s_fmt(out, size, "Wind %d to the %s", w < 0 ? -w : w, w > 0 ? "right" : "left");
}
static int cf_actions(g_action *a, char *line, int size) {
    int n = 0, s = me(), my = mine(), can;
    char t[120];
    g_action *x;
    line[0] = 0;
    if (!C.have) return 0;
    wind_text(C.disp.wind, line, size);
    s_cat(line, ".", size);
    if (s < 0 || !alive(&C.srv, s) || tb_over()) return 0;
    x = g_act(a, &n, A_ANGLE, "Angle", GA_SLIDER, my); x->value = &C.aim[0]; x->min = 0; x->max = 180;
    x = g_act(a, &n, A_POWER, "Power", GA_SLIDER, my); x->value = &C.aim[1]; x->min = 0; x->max = 100;
    g_act(a, &n, A_FIRE, "Fire", GA_PRIMARY, my && !C.busy);
    if (C.srv.moves[s] > 0) {
        can = my && !C.srv.moved;
        g_act(a, &n, A_LEFT, "Drive left", GA_PLAIN, can && !C.busy && C.prev[0].ok);
        g_act(a, &n, A_RIGHT, "Drive right", GA_PLAIN, can && !C.busy && C.prev[1].ok);
        C.dist = clampi(C.dist ? C.dist : max_cols(), 1, max_cols());
        x = g_act(a, &n, A_DIST, "Distance", GA_SLIDER, can); x->value = &C.dist; x->min = 1; x->max = max_cols();
        s_fmt(t, sizeof t, " You have %d of 4 drives left this game. You can use one a turn, before the shot.", C.srv.moves[s]);
        if (my && C.srv.moved) s_cpy(t, " You have already driven this turn. Fire now.", sizeof t);
        else if (can && (C.prev[0].ok || C.prev[1].ok)) {
            char u[60];
            if (C.prev[0].ok) { s_fmt(u, sizeof u, " Left goes to column %d.", C.prev[0].to); s_cat(t, u, sizeof t); }
            else s_cat(t, " You can't drive left.", sizeof t);
            if (C.prev[1].ok) { s_fmt(u, sizeof u, " Right goes to column %d.", C.prev[1].to); s_cat(t, u, sizeof t); }
            else s_cat(t, " You can't drive right.", sizeof t);
        }
        s_cat(line, t, size);
    }
    return n;
}
static void cf_act(int id) {
    switch (id) {
    case A_FIRE: fire(); break;
    case A_ANGLE: case A_POWER: C.touched = 1; break;
    case A_LEFT: drive('L'); break;
    case A_RIGHT: drive('R'); break;
    case A_DIST: C.prev_for[0] = 0; check_drive(); break;
    }
    tb_redraw();
}

static void cf_hint(char *out, int size) { s_fmt(out, size, "Your shot: angle %d, power %d", C.aim[0], C.aim[1]); }
static void cf_status(char *out, int size) {
    const model_t *m = C.have ? &C.disp : 0;
    int s;
    char t[96];
    out[0] = 0;
    if (!m) { s_cpy(out, "Waiting for players.", size); return; }
    for (s = 0; s < TANKS; s++) if (m->has_tank[s]) {
        if (m->tank_hp[s] > 0) s_fmt(t, sizeof t, "%c %s at column %d, %d hp. ", 'A' + s, tb_name(s), m->tank_x[s], m->tank_hp[s]);
        else s_fmt(t, sizeof t, "%c %s at column %d, destroyed. ", 'A' + s, tb_name(s), m->tank_x[s]);
        s_cat(out, t, size);
    }
    wind_text(m->wind, t, sizeof t);
    s_cat(out, t, size);
    s_cat(out, ".", size);
    if (mine()) { s_fmt(t, sizeof t, " Your shot: angle %d, power %d.", C.aim[0], C.aim[1]); s_cat(out, t, size); }
}

static int cf_describe(const char *text, char *out, int size) {
    s_words w;
    const char *k;
    char nm[40], t[40];
    s_split(&w, text);
    k = s_word(&w, 0);
    s_fmt(nm, sizeof nm, "Tank %c (%s)", 'A' + (int)s_num(s_word(&w, 1)), tb_name((int)s_num(s_word(&w, 1))));
    if (s_eq(k, "FIRE")) s_fmt(out, size, "%s fires: angle %s, power %s", nm, s_word(&w, 2), s_word(&w, 3));
    else if (s_eq(k, "HIT")) s_fmt(out, size, "The shell bursts at column %s", s_word(&w, 1));
    else if (s_eq(k, "OUT")) s_cpy(out, "The shell leaves the arena", size);
    else if (s_eq(k, "DMG")) s_fmt(out, size, "%s is hit: %s hp left", nm, s_word(&w, 2));
    else if (s_eq(k, "DIE")) s_fmt(out, size, "%s is destroyed", nm);
    else if (s_eq(k, "FALL")) s_fmt(out, size, "%s drops into the crater", nm);
    else if (s_eq(k, "N")) { wind_text((int)s_num(s_word(&w, 1)), t, sizeof t); s_cpy(out, t, size); }
    else if (s_eq(k, "MOVE")) s_fmt(out, size, "%s drives from column %s to %s (%s drive%s left)", nm, s_word(&w, 2), s_word(&w, 3), s_word(&w, 5), s_eq(s_word(&w, 5), "1") ? "" : "s");
    else if (s_eq(k, "END") && s_eq(s_word(&w, 1), "win")) {
        s_fmt(nm, sizeof nm, "Tank %c (%s)", 'A' + (int)s_num(s_word(&w, 2)), tb_name((int)s_num(s_word(&w, 2))));
        s_fmt(out, size, "Game over: %s wins, %s", nm, s_word(&w, 3));
    } else if (s_eq(k, "END") && s_eq(s_word(&w, 1), "draw")) s_fmt(out, size, "Game over: the last tanks destroyed each other, %s", s_word(&w, 2));
    else if (s_eq(k, "TRJ") || s_eq(k, "ZCH")) out[0] = 0;
    else return 0;
    return 1;
}

/* ---- drawing ------------------------------------------------------------------------------------------ */
static void paint_sky(pn_image *im, void *ctx) {
    float w = (float)im->w, h = (float)im->h, star = w / 900 > 1 ? w / 900 : 1;
    int i;
    pn_paint g = pn_linear(0, 0, 0, h, 0x0b1624, 1, 0x5d6f7c, 1), hills = pn_solid(0x1b2a38, 0.35f);
    pn_path p;
    (void)ctx;
    pn_paint_stop(&g, 0.55f, 0x22405e, 1);
    pn_fill_rect(im, 0, 0, w, h, &g);
    for (i = 0; i < 160; i++) {         /* stars, the same every time */
        pn_paint st = pn_solid(0xffffff, 0.25f + ((i * 31) % 7) / 12.0f);
        pn_fill_rect(im, (float)((i * 7919) % 1009) / 1009 * w, (float)((i * 104729) % 1013) / 1013 * h * 0.5f, star, star, &st);
    }
    pn_path_begin(&p);
    pn_path_point(&p, 0, h);
    for (i = 0; i <= 48; i++) pn_path_point(&p, i / 48.0f * w, h * (0.58f + 0.08f * (float)sin(i * 0.7) + 0.05f * (float)sin(i * 1.9 + 1)));
    pn_path_point(&p, w, h);
    pn_path_close(&p);
    pn_fill(im, &p, &hills);
}

static gx_item *box(g_scene *sc, float x, float y, float z, float w, float h, float d, float r, unsigned c) {
    gx_item *it = g_item(sc, GX_BOX);
    it->x = x; it->y = y; it->z = z; it->w = w; it->h = h; it->d = d; it->r = r; it->a = c;
    return it;
}
static void quad(g_scene *sc, float x, float y, float z, float w, float h, int shape, unsigned c, float a) {
    gx_item *it = g_item(sc, GX_QUAD);
    it->x = x; it->y = y; it->z = z; it->w = w; it->h = h; it->shape = shape; it->a = c; it->alpha = a;
}
static void label(g_scene *sc, float x, float y, float z, const char *t, float size, unsigned c, int align) {
    gx_item *it = g_item(sc, GX_TEXT);
    it->x = x; it->y = y; it->z = z; it->text = t; it->size = size; it->a = c; it->align = align;
}

static void tank(g_scene *sc, int s, double now, float x, float g) {
    static char names[TANKS][24];
    const model_t *m = &C.disp;
    float k = K(), cx = x + 0.5f, base = GY() - g, a, r, mzx, mzy, bw = 2.8f * k, by = base - 2.4f * k;
    int dead = m->tank_hp[s] <= 0 || m->gone[s];
    unsigned col = dead ? WRECK : SEAT[s];
    if (C.flash[s] && now - C.flash[s] < 500) { if ((int)((now - C.flash[s]) / 90) % 2 == 0) col = 0xffffff; }
    else C.flash[s] = 0;
    box(sc, cx, base - 0.3f * k, TZ - 0.8f, 2.7f * k, 0.6f * k, 1.6f, 0.25f * k, 0x2b2e33);
    box(sc, cx, base - 0.85f * k, TZ - 0.6f, 2.3f * k, 0.7f * k, 1.2f, 0.2f * k, col);
    a = (float)(s == me() && mine() && !C.has_cur ? C.aim[0] : m->aim[s][0] ? m->aim[s][0] : 90);
    if (C.has_cur && C.cur.kind == 1 && C.cur.seat == s) {
        float tt = ease((float)((now - C.cur.t0) / C.cur.turn_ms));
        a = C.cur.from_aim[0] + (C.cur.a - C.cur.from_aim[0]) * tt;
    }
    if (dead) a = s % 2 ? 160.0f : 20.0f;
    r = a * 3.14159265f / 180;
    mzx = cx; mzy = base - 1.15f * k;
    {
        gx_item *bar = box(sc, mzx + (float)cos(r) * 0.9f * k, mzy - (float)sin(r) * 0.9f * k, TZ - 0.2f, 1.7f * k, 0.26f * k, 0.4f, 0.1f * k, dead ? WRECK : 0xc9ced4);
        bar->rot = r;
    }
    {
        gx_item *t = g_item(sc, GX_DISC);
        t->x = mzx; t->y = mzy; t->z = TZ - 0.5f; t->r = 0.55f * k; t->h = 1.0f; t->a = col; t->b = col;
    }
    /* the hit points and the name, above */
    if (!dead) {
        float hp = m->tank_hp[s] / 100.0f;
        quad(sc, cx, by, TD + 1, bw, 0.36f * k, GX_RECT, 0x000000, 0.55f);
        quad(sc, cx - bw / 2 + bw * hp / 2, by, TD + 1.01f, bw * hp, 0.26f * k, GX_RECT, hp > 0.5f ? 0x6cc04a : hp > 0.25f ? 0xe8b33a : 0xe0574f, 1);
    }
    s_fmt(names[s], sizeof names[s], "%c %s", 'A' + s, tb_name(s));
    label(sc, cx, by - 1.1f * k, TD + 1, names[s], 0.75f * KL(), dead ? DIM : SEAT[s], GX_CENTER);
    if (!dead && !tb_over() && C.srv.turn == s && !C.has_cur && !C.nq) {
        float bob = tb_motion() ? (float)sin(now / 260) * 0.25f : 0;
        label(sc, cx, by - 1.6f * k - 0.9f * KL() + bob, TD + 1, TX_DOWN, 0.8f * KL(), SEAT[s], GX_CENTER);
    }
}

static int anim_now;
static void cf_frame(double now, g_scene *sc) {
    static char wind[64], aim_t[40], key[24];
    gx_item *it;
    float gy = GY(), k = K(), H;
    int s, i;
    if (!C.have) {
        sc->view.w = 40; sc->view.h = 20; sc->view.pad = 0.4f; sc->bg = 0x0e1620;
        it = g_item(sc, GX_BOARD); it->w = 40; it->h = 20; it->d = 0.3f; it->b = 0x1a2029; it->key = "cfwait"; it->paint = paint_sky;
        label(sc, 20, 10, 0.2f, "Waiting for players", 1.6f, INKC, GX_CENTER);
        return;
    }
    anim_now = advance(now);
    H = gy + BOTM;
    sc->view.w = (float)C.w; sc->view.h = H; sc->view.tilt = -5; sc->view.pad = 0.4f; sc->view.z = TD + 1; sc->bg = 0x0b121a; sc->top_room = 1;
    s_fmt(key, sizeof key, "cf%dx%d", C.w, (int)H);
    it = g_item(sc, GX_BOARD); it->w = (float)C.w; it->h = H; it->d = 0.4f; it->b = 0x121820; it->key = key; it->paint = paint_sky; it->spec = 0.02f;
    for (i = 0; i < C.w; i++) C.heights[i] = C.disp.h[i];
    s_fmt(C.terrain_key, sizeof C.terrain_key, "t%d", C.version);
    it = g_item(sc, GX_TERRAIN); it->x = 0; it->y = gy; it->heights = C.heights; it->nheights = C.w; it->d = TD; it->a = GRASS; it->b = DIRT;
    it->band = 0.8f; it->bottom = BOTM - 0.05f; it->key = C.terrain_key;
    box(sc, C.w / 2.0f, gy + (BOTM - 0.4f) / 2 + 0.2f, 0, (float)C.w, BOTM - 0.4f + 0.1f, TD + 0.15f, 0.05f, ROCK);
    /* where the last shell burst */
    if (C.disp.has_hit && !(C.has_cur && C.cur.kind == 1)) quad(sc, C.disp.hit[0] + 0.5f, gy - C.disp.hit[1], TD + 0.05f, 1.6f, 1.6f, GX_RING, FIRE_C, 0.45f);
    /* the tanks: on their ground, driving, or falling into a crater */
    for (s = 0; s < TANKS; s++) {
        float x, g;
        if (!C.disp.has_tank[s]) continue;
        x = (float)C.disp.tank_x[s]; g = ground(&C.disp, C.disp.tank_x[s]);
        if (C.has_cur && C.cur.kind == 2 && C.cur.seat == s) {
            float dt = ease((float)((now - C.cur.t0) / C.cur.dur)), fx = C.cur.from + (C.cur.to - C.cur.from) * dt;
            int xa = (int)floor(fx), xb = xa + 1 < C.w ? xa + 1 : C.w - 1;
            g = ground(&C.disp, xa) + (ground(&C.disp, xb) - ground(&C.disp, xa)) * (fx - xa);
            x = fx;
        }
        if (C.falls_t0[s]) {
            float ft = (float)((now - C.falls_t0[s]) / 450);
            if (ft >= 1) C.falls_t0[s] = 0;
            else g = C.falls_from[s] + (g - C.falls_from[s]) * ft * ft;
        }
        tank(sc, s, now, x, g);
    }
    /* where each drive would end, as faint marks */
    if (mine() && !C.has_cur && !C.nq && !C.srv.moved) {
        static const char *MARK[2] = {TX_LEFT " A", "D " TX_PLAY};
        int d;
        for (d = 0; d < 2; d++) if (C.prev[d].ok) {
            float tx = C.prev[d].to + 0.5f, tg = ground(&C.disp, C.prev[d].to);
            quad(sc, tx, gy - tg - 0.6f * k, TD + 0.1f, 2.5f * k, 1.2f * k, GX_ROUND, SEAT[me() % TANKS], 0.4f);
            label(sc, tx, gy - tg + 0.9f * KL(), TD + 0.1f, MARK[d], 0.6f * KL(), INKC, GX_CENTER);
        }
    }
    /* your aim: dots from the muzzle as long as the power (not the flight: the server works that out) */
    if (mine() && !C.has_cur && !C.nq && C.disp.has_tank[me()]) {
        float mx, my, ra = C.aim[0] * 3.14159265f / 180, fx, fy, fw, fh;
        int nd = C.aim[1] / 7 > 1 ? (C.aim[1] + 3) / 7 : 1;
        muzzle(&C.disp, me(), &mx, &my);
        for (i = 1; i <= nd; i++) {
            float dd = 1.2f * k + i * 0.9f * k;
            quad(sc, mx + (float)cos(ra) * dd, my - (float)sin(ra) * dd, TD + 0.2f, 0.38f * k, 0.38f * k, GX_DOT, HINT, 0.9f - 0.5f * i / nd);
        }
        fire_button(&fx, &fy, &fw, &fh);
        quad(sc, fx, fy, TD + 0.3f, fw, fh, GX_ROUND, 0xc0392b, C.busy ? 0.5f : 0.95f);
        label(sc, fx, fy, TD + 0.35f, "Fire", 0.9f * KL(), 0xffffff, GX_CENTER);
        s_fmt(aim_t, sizeof aim_t, "Angle %d" TX_DEG "  Power %d", C.aim[0], C.aim[1]);
        label(sc, 1.2f, 1.2f * KL() + 2.2f * KL(), TD + 0.3f, aim_t, 0.85f * KL(), INKC, GX_LEFT);
    }
    /* the shell in flight, and the burst */
    if (C.has_cur && C.cur.kind == 1 && C.cur.npath >= 2) {
        double el = now - C.cur.t0 - C.cur.turn_ms;
        if (el >= 0 && el < C.cur.fly) {
            float u = (float)(el / C.cur.fly) * (C.cur.npath - 1), fr, sx, sy;
            int j = (int)floor(u), q;
            if (j > C.cur.npath - 2) j = C.cur.npath - 2;
            fr = u - j;
            sx = C.cur.path[j][0] + (C.cur.path[j + 1][0] - C.cur.path[j][0]) * fr;
            sy = C.cur.path[j][1] + (C.cur.path[j + 1][1] - C.cur.path[j][1]) * fr;
            for (q = 0; q <= j; q++) quad(sc, C.cur.path[q][0], gy - C.cur.path[q][1], TD + 0.15f, 0.5f, 0.5f, GX_DOT, 0xffe2a8, 0.35f + 0.55f * q / (j > 1 ? j : 1));
            if (gy - sy < 0.5f) label(sc, clampf(sx, 1, C.w - 1.0f), 0.9f, TD + 0.3f, TX_UP, 1.1f * k, FIRE_C, GX_CENTER);
            else {
                it = g_item(sc, GX_DISC); it->x = sx; it->y = gy - sy; it->z = TZ; it->r = 0.42f * k; it->h = 0.6f; it->a = SHELL; it->b = SHELL;
                quad(sc, sx, gy - sy, TD + 0.25f, 1.1f * k, 1.1f * k, GX_DOT, FIRE_C, 0.35f);
            }
        } else if (el >= C.cur.fly && C.cur.has_hit) {
            float bt = (float)((el - C.cur.fly) / C.cur.boom), r = C.cur.hit[2] ? C.cur.hit[2] : 7, hx = C.cur.hit[0] + 0.5f, hy = gy - C.cur.hit[1];
            quad(sc, hx, hy, TD + 0.4f, 2 * r * ease(bt * 1.6f), 2 * r * ease(bt * 1.6f), GX_DOT, bt < 0.3f ? 0xfff1c1 : FIRE_C, 0.9f * (1 - bt) > 0 ? 0.9f * (1 - bt) : 0.001f);
            quad(sc, hx, hy, TD + 0.45f, 2.6f * r * ease(bt), 2.6f * r * ease(bt), GX_RING, 0xffffff, 0.7f * (1 - bt) > 0 ? 0.7f * (1 - bt) : 0.001f);
        }
    }
    /* the wind, at the top */
    {
        int w = C.disp.wind, n = w < 0 ? -w : w, o = 0;
        wind[0] = 0;
        if (!w) s_cpy(wind, "No wind", sizeof wind);
        else if (w < 0) { for (i = 0; i < n && o < 20; i++) wind[o++] = TX_LEFT[0]; wind[o] = 0; s_fmt(wind + o, (int)sizeof wind - o, "  Wind %d", n); }
        else { s_fmt(wind, sizeof wind, "Wind %d  ", n); o = (int)strlen(wind); for (i = 0; i < n && o < 60; i++) wind[o++] = TX_PLAY[0]; wind[o] = 0; }
        label(sc, 1.2f, 1.2f * KL(), TD + 0.3f, wind, 0.85f * KL(), w ? 0xcfe6ff : DIM, GX_LEFT);
    }
}
static int cf_animating(double now) { return anim_now || advance(now ? now : C.last_now); }
static unsigned cf_seat_color(int s) { return s >= 0 && s < TANKS ? SEAT[s] : 0; }

const game_def g_cannonfire = {"cannonfire/1", "Cannon Fire", cf_open, cf_close, cf_view, cf_event, cf_describe, cf_frame, cf_animating,
                               cf_pointer, cf_key, cf_status, cf_hint, cf_actions, cf_act, cf_seat_color, 0, 0, 0, 0, 0, 0};
