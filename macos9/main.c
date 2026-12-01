/* ParlorNet Play for Mac OS 9: the program. It starts the Toolbox, opens a window with an OpenGL context, starts the
 * core with pn_start() and then runs the event loop, which calls pn_frame(), pn_pointer(), pn_key() and pn_timer() and
 * gives what Open Transport reads to pn_conn_bytes(). */
#include <Multiverse.h>
#include <stdio.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/gfx.h"
#include "mac.h"

#include "version.h"

enum { ALERT_ERROR = 128, ALERT_ABOUT = 129, DIALOG_SERVER = 130 };
enum { MENU_APPLE = 128, MENU_FILE = 129, MENU_EDIT = 130, MENU_VIEW = 131 };
enum { VIEW_RATE = 1 };
enum { FILE_SERVER = 1, FILE_QUIT = 3 };
enum { EDIT_CUT = 3, EDIT_COPY = 4, EDIT_PASTE = 5, EDIT_CLEAR = 6 };
#define ZOOM_DOC_PROC 8
#define SUSPEND_RESUME 1
#define RESUME_FLAG 1

static void update_title(void);

static WindowPtr win;
static int running = 1, need_frame = 1, in_front = 1, button_down;
static Point last_mouse = {-1, -1};
static int mouse_inside;
static int cursor_shape;
static int win_active = 1;              /* the window is the active one, which is not what FrontWindow says when a floating window such as the Control Strip is up */
static int own_pointer;                 /* the system's pointer is hidden and the program draws one */
static Point own_at = {-1, -1};

/* what the title bar says, when the player turned the report on with Command-D: the last mouse event, where it was in
 * the screen's and the window's coordinates, and what the core was given. It is set when an event comes, at most once a second. */
static int debug_on, debug_events, debug_dirty;
static char debug_text[120];
static double title_since;

/* The readout in the corner of the frame (View > Show Frame Rate, Command-F), which is on until the player turns it off.
 * It counts the frames the program presented with the swap, and, apart from them, the requests for a frame. */
static int perf_on = 1, perf_refresh;
static long perf_frames, perf_requests;
static double perf_ms, perf_since;
static char perf_shown[320];
static pm_view sent_view;               /* the window as the context was last told about it */
static int sent_have;
static pm_watch watch;                  /* what the driver would hold for, counted while the readout is on */

/* a frame is wanted: counted, so that the readout can say whether the program idles */
static void want_frame(void) {
    need_frame = 1;
    perf_requests++;
}

/* ---- the platform's own calls ---- */
double pf_now_ms(void) { return (double)TickCount() * (1000.0 / 60.0); }
void pf_redraw(void) { want_frame(); }
void pf_timer(int id, int ms) { pm_timer_set(id, pf_now_ms() + ms); }
void pf_cursor(int shape) {
    if (shape != cursor_shape) { cursor_shape = shape; if (own_pointer) want_frame(); }
}
void pf_conn_open(void) { pm_conn_open(); }
void pf_conn_send(const char *line) { pm_conn_send(line); }
void pf_conn_close(void) { pm_conn_close(); }
int pf_conn_open_now(void) { return pm_conn_is_up(); }

void pf_size(int *w, int *h, float *scale) {
    Rect r = win->portRect;
    *w = r.right - r.left;
    *h = r.bottom - r.top;
    *scale = 1;
}

void *pm_window(void) { return win; }

void pm_set_title(const char *text) {
    Str255 p;
    size_t n = strlen(text);
    if (n > 200) n = 200;
    p[0] = (unsigned char)n;
    memcpy(p + 1, text, n);
    if (win) SetWTitle(win, p);
}

/* ---- messages ---- */
/* A menu, a dialog or an alert was on the screen over the window. The program draws its whole frame again, and the
 * context is told that the window's visible region may have changed. */
static void read_view(pm_view *v) {
    GrafPtr save;
    Point o;
    RgnHandle vis;
    volatile unsigned long where = 0x9D6;         /* the address goes through a variable so that it is not taken for a null pointer */
    memset(v, 0, sizeof *v);
    v->front = *(volatile long *)where;           /* WindowList, the front window */
    if (!win) return;
    GetPort(&save);
    SetPort(win);
    o.h = win->portRect.left;
    o.v = win->portRect.top;
    LocalToGlobal(&o);
    SetPort(save);
    v->left = o.h;
    v->top = o.v;
    v->width = win->portRect.right - win->portRect.left;
    v->height = win->portRect.bottom - win->portRect.top;
    vis = win->visRgn;
    if (vis && *vis) {
        v->vis_size = (*vis)->rgnSize;
        v->vis_top = (*vis)->rgnBBox.top;
        v->vis_left = (*vis)->rgnBBox.left;
        v->vis_bottom = (*vis)->rgnBBox.bottom;
        v->vis_right = (*vis)->rgnBBox.right;
    }
}

static int menu_is_down(void) {
    volatile unsigned long where = 0xA26;         /* TheMenu, the number of the menu that is pulled down, or 0 */
    return *(volatile short *)where != 0;
}

/* The context is told about the window only when its size, place or visible region really changed. Each call can make
 * the driver look at the window again, so a menu, a dialog or an update that changed nothing does not make one. */
static void tell_context_if_changed(void) {
    pm_view v;
    if (!win) return;
    read_view(&v);
    if (!sent_have || !pm_view_same(&v, &sent_view)) {
        sent_view = v;
        sent_have = 1;
        pm_gl_resized();
    }
}

static void redraw_after_system(void) {
    tell_context_if_changed();
    want_frame();
}

static void pstr(Str255 out, const char *text) {
    size_t n = strlen(text);
    if (n > 250) n = 250;
    out[0] = (unsigned char)n;
    memcpy(out + 1, text, n);
}

static void alert(int id, const char *a, const char *b) {
    Str255 p0, p1;
    pstr(p0, a);
    pstr(p1, b);
    ParamText(p0, p1, "\p", "\p");
    pm_cursor_show();
    InitCursor();
    if (id == ALERT_ERROR) StopAlert(id, 0);
    else NoteAlert(id, 0);
    redraw_after_system();
}

static void about(void) {
    char line[240];
    snprintf(line, sizeof line, "Draws with OpenGL using %s, %s. Connects to %s.",
             pm_gl_renderer()[0] ? pm_gl_renderer() : "no renderer", pm_gl_format()[0] ? pm_gl_format() : "no pixel format",
             pm_conn_has_server() ? "the parlor you chose" : "no parlor");
    alert(ALERT_ABOUT, "ParlorNet Play " PN_VERSION " for Mac OS 9", line);
}

/* The parlor's address, asked in a dialog. Returns 1 when the player chose one and it is stored. */
static int ask_server(void) {
    DialogPtr d;
    short item = 0, type;
    Handle h;
    Rect box;
    Str255 text;
    char buf[300], host[260];
    int port, done = 0, chose = 0;
    pm_cursor_show();
    InitCursor();
    d = GetNewDialog(DIALOG_SERVER, 0, (WindowPtr)-1);
    if (!d) { redraw_after_system(); return 0; }
    GetDialogItem(d, 4, &type, &h, &box);
    if (pf_store_get("server", buf, sizeof buf) <= 0) strcpy(buf, PM_DEFAULT_SERVER);
    pstr(text, buf);
    SetDialogItemText(h, text);
    SelectDialogItemText(d, 4, 0, 32767);
    SetDialogDefaultItem(d, 1);
    SetDialogCancelItem(d, 2);
    while (!done) {
        ModalDialog(0, &item);
        if (item == 1) {
            GetDialogItemText(h, text);
            memcpy(buf, text + 1, text[0]);
            buf[text[0]] = 0;
            if (pm_parse_server(buf, host, sizeof host, &port)) { pf_store_set("server", buf); pm_conn_set_server(buf); chose = 1; done = 1; }
            else SysBeep(1);
        } else if (item == 2) done = 1;
    }
    DisposeDialog(d);
    redraw_after_system();
    return chose;
}

/* ---- the menus ---- */
static void make_menus(void) {
    MenuHandle m = NewMenu(MENU_APPLE, "\p\024");
    AppendMenu(m, "\pAbout ParlorNet Play\311;(-");
    AppendResMenu(m, 'DRVR');
    InsertMenu(m, 0);
    m = NewMenu(MENU_FILE, "\pFile");
    AppendMenu(m, "\pParlor Address\311;(-;Quit/Q");
    InsertMenu(m, 0);
    m = NewMenu(MENU_EDIT, "\pEdit");
    AppendMenu(m, "\p(Undo/Z;(-;(Cut/X;(Copy/C;(Paste/V;(Clear");
    InsertMenu(m, 0);
    m = NewMenu(MENU_VIEW, "\pView");
    AppendMenu(m, "\pShow Frame Rate/F");
    CheckItem(m, VIEW_RATE, perf_on);
    InsertMenu(m, 0);
    DrawMenuBar();
}

static int scrap_has_text(void) {
    long off;
    Handle h = NewHandle(0);
    long n;
    if (!h) return 0;
    n = GetScrap(h, 'TEXT', &off);
    DisposeHandle(h);
    return n > 0;
}

/* Paste is on while a field has the keyboard and the scrap holds text. */
static void adjust_menus(void) {
    MenuHandle m = GetMenuHandle(MENU_EDIT);
    if (!m) return;
    if (pm_typing() && scrap_has_text()) EnableItem(m, EDIT_PASTE); else DisableItem(m, EDIT_PASTE);
}

/* The scrap's text typed into the field as keys, up to the first line break, for as much as a field holds. */
static void paste(void) {
    long off, n, i;
    Handle h;
    int sent = 0;
    if (!pm_typing()) return;
    h = NewHandle(0);
    if (!h) return;
    n = GetScrap(h, 'TEXT', &off);
    if (n > 0) {
        HLock(h);
        for (i = 0; i < n && sent < 300; i++) {
            unsigned char c = (unsigned char)(*h)[i];
            if (c == '\r' || c == '\n') break;
            if (c == '\t') c = ' ';
            if (c >= 32 && c < 127) { pn_key(c, 0, 0); sent++; }
        }
    }
    DisposeHandle(h);
}

/* The readout on or off, kept in the preferences. */
static void set_readout(int on) {
    MenuHandle m = GetMenuHandle(MENU_VIEW);
    perf_on = on;
    if (m) CheckItem(m, VIEW_RATE, on);
    pf_store_set("framerate", on ? "1" : "0");
    perf_shown[0] = 0;
    if (!on) pn_readout("");
    perf_since = pf_now_ms();
    perf_frames = perf_requests = 0;
    perf_ms = 0;
    memset(&watch, 0, sizeof watch);
    perf_refresh = 1;
    need_frame = 1;                    /* the frame that shows it or takes it away is not counted */
}

/* The clock is the system's tick, a sixtieth of a second, so a single frame is measured to that, and a second of them is
 * averaged. */
static double microseconds(void) { return pf_now_ms() * 1000.0; }

/* Once a second: the frames a second, the milliseconds a frame, what the core drew, and what the driver was told. */
static void perf_tick(double now) {
    char text[320], mode[24];
    long fps10, ms10, rq10;
    const gx_stats *g;
    double secs;
    int idle;
    volatile unsigned long where = 0x8CC;         /* CrsrVis: not 0 while the system's pointer is drawn */
    char looks[100];
    if (!perf_on || now - perf_since < 1000) return;
    secs = (now - perf_since) / 1000.0;
    fps10 = (long)(perf_frames * 10.0 / secs + 0.5);
    ms10 = perf_frames ? (long)(perf_ms * 10.0 / perf_frames / 1000.0 + 0.5) : 0;
    rq10 = (long)(perf_requests * 10.0 / secs + 0.5);
    idle = perf_frames == 0;
    g = gx_stats_last();
    strcpy(mode, gx_detail() == GX_LOW ? "Low" : gx_detail() == GX_HIGH ? "High" : "Extreme");
    pm_watch_text(&watch, looks, sizeof looks);
    snprintf(text, sizeof text, "%ld.%ld frames a second, %ld.%ld ms a frame\n%s detail, %ld draw calls, %ld triangles a frame\n%ld.%ld redraw requests a second\n%s, %s\n%s, pointer flag %d",
             fps10 / 10, fps10 % 10, ms10 / 10, ms10 % 10, mode, g->calls, g->tris, rq10 / 10, rq10 % 10,
             pm_gl_renderer()[0] ? pm_gl_renderer() : "no renderer", pm_gl_format()[0] ? pm_gl_format() : "no pixel format",
             looks, (int)*(volatile signed char *)where);
    perf_since = now;
    perf_frames = perf_requests = 0;
    perf_ms = 0;
    if (!strcmp(text, perf_shown)) return;
    strcpy(perf_shown, text);
    pn_readout(text);
    if (idle) perf_refresh = need_frame = 1;     /* an idle program shows that it is idle; this frame is not counted */
}

static void do_menu(long result) {
    int menu = (int)(result >> 16), item = (int)(result & 0xFFFF);
    if (menu == MENU_APPLE) {
        if (item == 1) about();
        else {
            Str255 name;
            GetMenuItemText(GetMenuHandle(MENU_APPLE), item, name);
            OpenDeskAcc(name);
        }
    } else if (menu == MENU_FILE) {
        if (item == FILE_SERVER) { if (ask_server()) { update_title(); pm_conn_close(); } }
        else if (item == FILE_QUIT) running = 0;
    } else if (menu == MENU_EDIT) {
        if (item == EDIT_PASTE) paste();
    } else if (menu == MENU_VIEW) {
        if (item == VIEW_RATE) set_readout(!perf_on);
    }
    HiliteMenu(0);
    redraw_after_system();
}

/* ---- the window ---- */
static void window_changed(void) {
    tell_context_if_changed();
    pn_resize();
    want_frame();
}

/* The color of the core's background, UI_BG in core/ui.h. What the Toolbox paints in the window itself, when it erases an
 * update, and what the OpenGL driver shows while a menu is down or another window is over this one, is then this
 * color and not white. */
static void dark(RGBColor *c) {
    c->red = 0x1414;
    c->green = 0x1717;
    c->blue = 0x1B1B;
}

static void dark_window(void) {
    RGBColor c;
    /* a window color table has the layout of a color table: a seed, a reserved word, the number of entries less one, and the entries */
    CTabHandle t = (CTabHandle)NewHandleClear(sizeof(ColorTable) + 4 * sizeof(ColorSpec));
    int i;
    dark(&c);
    if (t) {
        (*t)->ctSize = 4;
        for (i = 0; i < 5; i++) (*t)->ctTable[i].value = (short)i;
        (*t)->ctTable[0].rgb = c;               /* the contents */
        SetWinColor(win, t);
    }
    RGBBackColor(&c);
    EraseRect(&win->portRect);
}

static void make_window(void) {
    Rect screen = qd.screenBits.bounds, r;
    int sw = screen.right - screen.left, sh = screen.bottom - screen.top, w, h;
    w = sw - 24 > 1280 ? 1280 : sw - 24;
    h = sh - 70 > 960 ? 960 : sh - 70;
    SetRect(&r, screen.left + (sw - w) / 2, screen.top + 44, screen.left + (sw - w) / 2 + w, screen.top + 44 + h);
    win = NewCWindow(0, &r, "\pParlorNet Play", true, ZOOM_DOC_PROC, (WindowPtr)-1, true, 0);
    SetPort(win);
    dark_window();
}

static void update_title(void) {
    char host[260];
    int port;
    char text[300];
    if (pm_conn_has_server()) {
        char s[300];
        if (pf_store_get("server", s, sizeof s) <= 0) strcpy(s, PM_DEFAULT_SERVER);
        pm_parse_server(s, host, sizeof host, &port);
        snprintf(text, sizeof text, "ParlorNet Play - %s", host);
    } else snprintf(text, sizeof text, "ParlorNet Play");
    pm_set_title(text);
}

/* ---- events ---- */
static void to_local(Point global, Point *local) {
    GrafPtr save;
    GetPort(&save);
    SetPort(win);
    *local = global;
    GlobalToLocal(local);
    SetPort(save);
}

static void pointer(int kind, Point where, int mods, Point global, const char *source) {
    int m = 0;
    if (debug_on && kind != PN_MOVE) {
        snprintf(debug_text, sizeof debug_text, "%s #%d screen %d,%d window %d,%d given %s", source, ++debug_events, global.h, global.v, where.h, where.v,
                 kind == PN_DOWN ? "DOWN" : kind == PN_UP ? "UP" : kind == PN_LEAVE ? "LEAVE" : "MOVE");
        debug_dirty = 1;
    }
    if (mods & PM_SHIFT) m |= PN_SHIFT;
    if (mods & PM_CONTROL) m |= PN_CTRL;
    if (mods & PM_OPTION) m |= PN_ALT;
    if (mods & PM_CMD) m |= PN_CMD;
    pn_pointer(kind, (float)where.h, (float)where.v, 0, 0, m);
}

/* Command-D: the title bar reports what arrives, and the title comes back when it is turned off */
static void toggle_debug(void) {
    debug_on = !debug_on;
    debug_events = 0;
    title_since = 0;
    strcpy(debug_text, "waiting for a mouse event");
    debug_dirty = 1;
    if (!debug_on) update_title();
}

/* The title is set when a mouse event came, and at most once a second. Setting it draws the title bar with QuickDraw. */
static void show_debug(double now) {
    if (!debug_on || !debug_dirty || now - title_since < 1000) return;
    debug_dirty = 0;
    title_since = now;
    pm_set_title(debug_text);
}

static void mouse_down(EventRecord *e) {
    WindowPtr w;
    short part = FindWindow(e->where, &w);
    Rect limit;
    switch (part) {
    case inMenuBar: pm_cursor_show(); own_pointer = 0; adjust_menus(); do_menu(MenuSelect(e->where)); break;
    case inSysWindow: SystemClick(e, w); break;
    case inDrag:
        limit = (*GetGrayRgn())->rgnBBox;
        DragWindow(w, e->where, &limit);
        window_changed();
        break;
    case inGoAway: if (TrackGoAway(w, e->where)) running = 0; break;
    case inGrow: {
        Rect lim;
        long size;
        SetRect(&lim, 320, 240, 4000, 4000);
        size = GrowWindow(w, e->where, &lim);
        if (size) { SizeWindow(w, (short)(size & 0xFFFF), (short)(size >> 16), true); window_changed(); }
        break;
    }
    case inZoomIn: case inZoomOut:
        if (TrackBox(w, e->where, part)) {
            SetPort(w);
            ZoomWindow(w, part, true);
            window_changed();
        }
        break;
    case inContent:
        /* FrontWindow is a floating window, such as the Control Strip, when one is up, so the click is judged by whether this window is active */
        if (!win_active) { SelectWindow(w); break; }
        if (!button_down) {         /* a press the poll already gave the core is not given twice */
            Point p;
            to_local(e->where, &p);
            button_down = 1;
            last_mouse = p;
            pointer(PN_DOWN, p, e->modifiers, e->where, "down");
        }
        break;
    default: break;
    }
}

static void mouse_up(EventRecord *e) {
    Point p;
    if (!button_down) return;
    button_down = 0;
    to_local(e->where, &p);
    last_mouse = p;
    pointer(PN_UP, p, e->modifiers, e->where, "up");
}

static void key_down(EventRecord *e) {
    int ch = (int)(e->message & charCodeMask), vk = (int)((e->message & keyCodeMask) >> 8), mods, k;
    if ((e->modifiers & cmdKey) && (ch == 'd' || ch == 'D')) { toggle_debug(); return; }
    if (e->modifiers & cmdKey) {
        long r;
        pm_cursor_show();
        own_pointer = 0;
        adjust_menus();
        r = MenuKey((CharParameter)ch);
        if (r >> 16) { do_menu(r); return; }
    }
    k = pm_key(ch, vk, e->modifiers, &mods);
    if (k) pn_key(k, mods, 0);
}

static pascal OSErr ae_quit(const AppleEvent *event, AppleEvent *reply, long refcon) {
    (void)event; (void)reply; (void)refcon;
    running = 0;
    return noErr;
}
static pascal OSErr ae_ignore(const AppleEvent *event, AppleEvent *reply, long refcon) {
    (void)event; (void)reply; (void)refcon;
    return noErr;
}

static void os_event(EventRecord *e) {
    if (((e->message >> 24) & 0xFF) == SUSPEND_RESUME) {
        int resume = (int)(e->message & RESUME_FLAG);
        in_front = resume;
        pn_visible(resume);
        if (resume) want_frame();
    }
}

static void handle(EventRecord *e) {
    switch (e->what) {
    case mouseDown: mouse_down(e); break;
    case mouseUp: mouse_up(e); break;
    case keyDown: case autoKey: key_down(e); break;
    case updateEvt: {
        WindowPtr w = (WindowPtr)e->message;
        BeginUpdate(w);
        if (w == win) {
            RGBColor c;
            GrafPtr save;
            GetPort(&save);
            SetPort(win);
            dark(&c);
            RGBBackColor(&c);
            EraseRect(&win->portRect);
            SetPort(save);
        }
        EndUpdate(w);
        if (w == win) redraw_after_system();
        break;
    }
    case activateEvt:
        if ((WindowPtr)e->message == win) {
            win_active = (e->modifiers & activeFlag) != 0;
            if (!win_active) { pm_cursor_show(); own_pointer = 0; }
            redraw_after_system();
        }
        break;
    case osEvt: os_event(e); break;
    case kHighLevelEvent: AEProcessAppleEvent(e); break;
    default: break;
    }
}

/* The pointer moves are found by asking where it is, since the system sends no event for a move. */
static void poll_mouse(void) {
    Point g, p;
    WindowPtr over;
    int own;
    GetMouse(&g);
    LocalToGlobal(&g);
    to_local(g, &p);
    over = 0;
    if (in_front && FindWindow(g, &over) != inContent) over = 0;
    own = pm_own_pointer(in_front, win_active, over == win);
    if (over == win) {
        if (!mouse_inside) mouse_inside = 1;
        if (p.h != last_mouse.h || p.v != last_mouse.v) {
            last_mouse = p;
            pointer(PN_MOVE, p, 0, g, "move");
        }
    } else {
        if (mouse_inside) {
            mouse_inside = 0;
            if (!button_down) pointer(PN_LEAVE, p, 0, g, "leave");
        }
        if (button_down && (p.h != last_mouse.h || p.v != last_mouse.v)) {
            last_mouse = p;
            pointer(PN_MOVE, p, 0, g, "drag");
        }
    }
    /* the system's pointer is hidden, and the program draws its own, only while the pointer is over the contents */
    if (own) {
        pm_cursor_hide();
        if (!own_pointer || p.h != own_at.h || p.v != own_at.v) want_frame();
        own_at = p;
    } else if (own_pointer) {
        pm_cursor_show();
        want_frame();
    }
    own_pointer = own;
    /* A press whose event has not come yet, or never comes (a driver can keep the events of a button to itself), is
     * found by asking the button, so a click always reaches the core: its press now, and its release when the button is up */
    if (!button_down && own && win_active && Button()) {
        button_down = 1;
        last_mouse = p;
        pointer(PN_DOWN, p, 0, g, "down (polled)");
    }
    if (button_down && !Button()) {            /* the release was missed, as when a menu or a dialog took it */
        button_down = 0;
        pointer(PN_UP, p, 0, g, "up (missed)");
    }
}

static void run(void) {
    EventRecord e;
    while (running) {
        int id;
        double now;
        if (WaitNextEvent(everyEvent, &e, need_frame ? 0 : 2, 0)) {
            /* every event that is waiting is handled before the next frame, which can take a while on a slow card */
            do handle(&e); while (running && WaitNextEvent(everyEvent, &e, 0, 0));
        }
        poll_mouse();
        now = pf_now_ms();
        pm_conn_idle(now);
        while ((id = pm_timer_pop(now)) >= 0) pn_timer(id);
        if (need_frame) {
            int w, h, counted = !perf_refresh;
            float scale;
            double t0 = microseconds();
            need_frame = 0;
            perf_refresh = 0;
            pn_frame();
            if (own_pointer) {
                pf_size(&w, &h, &scale);
                pm_cursor_draw(cursor_shape, own_at.h, own_at.v, w, h);
            }
            pm_gl_swap();
            if (counted) {                         /* one swap, one frame */
                perf_frames++;
                perf_ms += microseconds() - t0;
            }
            if (perf_on) {
                pm_view v;
                read_view(&v);
                pm_watch_baseline(&watch, &v);     /* what the driver compares with, as a swap leaves it */
            }
        }
        if (perf_on) {
            pm_view v;
            read_view(&v);
            pm_watch_sample(&watch, &v, menu_is_down());
        }
        perf_tick(now);
        show_debug(now);
    }
}

int main(void) {
    static const pm_conn_events events = { pn_conn_up, pn_conn_bytes, pn_conn_down, pn_conn_note };
    char saved[300];
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0);
    InitCursor();
    FlushEvents(everyEvent, 0);
    MaxApplZone();
    AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(ae_quit), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, NewAEEventHandlerUPP(ae_ignore), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments, NewAEEventHandlerUPP(ae_ignore), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEPrintDocuments, NewAEEventHandlerUPP(ae_ignore), 0, false);
    pm_prefs_load();
    {
        char v[8];
        perf_on = pf_store_get("framerate", v, sizeof v) > 0 ? v[0] != '0' : 1;     /* on, in this build, until it is turned off */
    }
    make_menus();
    if (!pm_gl_load()) { alert(ALERT_ERROR, pm_gl_error(), ""); return 1; }
    if (!pm_ot_start()) { alert(ALERT_ERROR, "Open Transport is not available on this Mac, so the program cannot reach a parlor.", ""); return 1; }
    pm_conn_init(&pm_ot, &events);
    /* a first launch connects to the public parlor; the address is stored only when the player chooses another */
    pm_conn_set_server(pf_store_get("server", saved, sizeof saved) > 0 ? saved : PM_DEFAULT_SERVER);
    if (!pm_conn_has_server() && !ask_server()) return 0;
    make_window();
    if (!pm_gl_open(win)) { alert(ALERT_ERROR, pm_gl_error(), ""); return 1; }
    update_title();
    read_view(&sent_view);               /* what the context was made with is the window as it is */
    sent_have = 1;
    pm_sound_start();
    pn_start();
    run();
    pm_cursor_show();
    pm_conn_close();
    pm_sound_stop();
    pm_gl_close();
    pm_ot_stop();
    return 0;
}
