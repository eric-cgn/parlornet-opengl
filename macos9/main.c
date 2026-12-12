/* ParlorNet Play for Mac OS 9: the program. It starts the Toolbox, opens a window with an OpenGL context, starts the
 * core with pn_start() and then runs the event loop, which calls pn_frame(), pn_pointer(), pn_key() and pn_timer() and
 * gives what Open Transport reads to pn_conn_bytes(). */
#include <Multiverse.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/platform.h"
#include "../core/gfx.h"
#include "mac.h"

#include "version.h"

enum { ALERT_ERROR = 128, ALERT_ABOUT = 129, DIALOG_SERVER = 130 };
enum { MENU_APPLE = 128, MENU_FILE = 129, MENU_EDIT = 130, MENU_VIEW = 131 };
enum { VIEW_RATE = 1, VIEW_FULL = 2 };
enum { FILE_SERVER = 1, FILE_QUIT = 3 };
enum { EDIT_CUT = 3, EDIT_COPY = 4, EDIT_PASTE = 5, EDIT_CLEAR = 6 };
#define ZOOM_DOC_PROC 8
#define PLAIN_BOX_PROC 2
#define VK_F 0x03
#define VK_E 0x0E
#define STACK_ROOM (512L * 1024)
#define SUSPEND_RESUME 1
#define RESUME_FLAG 1

static void update_title(void);
static void write_events(void);
static int screen_bits(void);
static char screen_line[100];           /* the screen's depth in words, for the readout */

static WindowPtr win, doc_win, full_win;     /* win is the window the program draws into: the document window, or the one that fills the screen */
static int full, menubar_hidden;
static void set_fullscreen(int on);
static int fs_want = -1;                /* a change of full screen that is waiting for the top of the event loop */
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
static char perf_shown[1000];
/* the swaps, to the sixtieth of a second: the gap before each, how long each took, how many came right after another and how many
 * waited, which is what a swap does while the frame before it is still in flight in the driver */
static double swap_end_ms = -1, gap_min = 1e9, gap_max, gap_last, swap_long;
static long swaps_quick, swaps_waited;
static pm_view sent_view;               /* the window as the context was last told about it */
static int sent_have;
static pm_watch watch;                  /* what the driver would hold for, looked at every 30 ms (watch_fire) */
static long events_note;                /* the tick when Play Events.txt was written, which the readout says for a few seconds */
static int events_written;              /* 1 when it was written, -1 when it could not be */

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
    if (shape == PF_CUR_POINTER) shape = PF_CUR_DEFAULT;    /* on the Mac a thing to press keeps the arrow */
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
    char mac[256];
    int n = pm_utf8_to_macroman(text, mac, 201);
    p[0] = (unsigned char)n;
    memcpy(p + 1, mac, (size_t)n);
    if (win) { pm_trace("call", "SetWTitle"); SetWTitle(win, p); }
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
    char mac[256];
    int n = pm_utf8_to_macroman(text, mac, 251);       /* the dialogs' text is Mac Roman */
    out[0] = (unsigned char)n;
    memcpy(out + 1, mac, (size_t)n);
}

static void alert(int id, const char *a, const char *b) {
    Str255 p0, p1;
    pstr(p0, a);
    pstr(p1, b);
    ParamText(p0, p1, "\p", "\p");
    pm_trace("call", "Alert");
    pm_cursor_show();
    InitCursor();
    pm_cursor_forget();
    if (id == ALERT_ERROR) StopAlert(id, 0);
    else NoteAlert(id, 0);
    redraw_after_system();
}

static void about(void) {
    char line[250];
    snprintf(line, sizeof line, "Play draws with OpenGL using %s, %s, %s. The screen is at %s (%d-bit). Play %s.",
             pm_gl_renderer()[0] ? pm_gl_renderer() : "no renderer", pm_gl_format()[0] ? pm_gl_format() : "no pixel format",
             pm_gl_color()[0] ? pm_gl_color() : "no color format", pm_screen_name(screen_bits()), screen_bits(),
             pm_conn_has_server() ? "connects to the parlor you chose" : "has no parlor to connect to");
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
    pm_cursor_forget();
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
    AppendMenu(m, "\pParlor Address\311/L;(-;Quit/Q");
    InsertMenu(m, 0);
    m = NewMenu(MENU_EDIT, "\pEdit");
    AppendMenu(m, "\p(Undo/Z;(-;(Cut/X;(Copy/C;(Paste/V;(Clear");
    InsertMenu(m, 0);
    m = NewMenu(MENU_VIEW, "\pView");
    AppendMenu(m, "\pShow Frame Rate/F;Enter Full Screen");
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
    perf_refresh = 1;
    need_frame = 1;                    /* the frame that shows it or takes it away is not counted */
}

/* The clock is the system's tick, a sixtieth of a second, so a single frame is measured to that, and a second of them is
 * averaged. */
static double microseconds(void) { return pf_now_ms() * 1000.0; }

/* Once a second: the frames a second, the milliseconds a frame, what the core drew, and what the driver was told. */
static void perf_tick(double now) {
    char text[1000], mode[40];
    long fps10, ms10, rq10;
    const gx_stats *g;
    double secs;
    int idle;
    volatile unsigned long where = 0x8CC;         /* CrsrVis: not 0 while the system's pointer is drawn */
    char looks[200], ups[100], note[60], swaps[120];
    long since;
    if (!perf_on || now - perf_since < 1000) return;
    secs = (now - perf_since) / 1000.0;
    fps10 = (long)(perf_frames * 10.0 / secs + 0.5);
    ms10 = perf_frames ? (long)(perf_ms * 10.0 / perf_frames / 1000.0 + 0.5) : 0;
    rq10 = (long)(perf_requests * 10.0 / secs + 0.5);
    idle = perf_frames == 0;
    g = gx_stats_last();
    strcpy(mode, gx_detail() == GX_LOW ? "Low" : "High");
    if (gx_large()) strcat(mode, ", large textures");
    pm_watch_text(&watch, TickCount(), looks, sizeof looks);
    since = pm_evlog_since_update(TickCount());
    if (since < 0) snprintf(ups, sizeof ups, "update events: none");
    else snprintf(ups, sizeof ups, "update events: %ld in the last minute, the last %ld s ago", pm_evlog_updates_within(TickCount(), 3600), since / 60);
    note[0] = 0;
    if (events_written && TickCount() - events_note < 600)
        snprintf(note, sizeof note, "\n%s", events_written > 0 ? "Play Events.txt was written" : "Play Events.txt could not be written");
    if (gap_min > gap_max) snprintf(swaps, sizeof swaps, "swaps: none counted");
    else snprintf(swaps, sizeof swaps, "swaps: %ld back to back, %ld delayed, longest %ld ms, gaps %ld to %ld ms, last %ld ms",
                  swaps_quick, swaps_waited, (long)(swap_long + 0.5), (long)(gap_min + 0.5), (long)(gap_max + 0.5), (long)(gap_last + 0.5));
    snprintf(text, sizeof text, "%ld.%ld frames a second, %ld.%ld ms a frame\n%s detail, %ld draw calls, %ld triangles a frame\n%ld.%ld redraw requests a second\n"
             "%s\n%s, %s\npresent: %s, pointer flag %d\n%s, %s\n%s\n%s\nCommand-Shift-E writes Play Events.txt%s",
             fps10 / 10, fps10 % 10, ms10 / 10, ms10 % 10, mode, g->calls, g->tris, rq10 / 10, rq10 % 10, swaps,
             pm_gl_renderer()[0] ? pm_gl_renderer() : "no renderer", pm_gl_format()[0] ? pm_gl_format() : "no pixel format",
             pm_present_name(pm_gl_present()), (int)*(volatile signed char *)where, screen_line, pm_gl_color(), ups, looks, note);
    swaps_quick = swaps_waited = 0;
    swap_long = gap_max = 0;
    gap_min = 1e9;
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
        else if (item == VIEW_FULL) fs_want = !full;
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

static void dark_window(WindowPtr w) {
    RGBColor c;
    /* a window color table has the layout of a color table: a seed, a reserved word, the number of entries less one, and the entries */
    CTabHandle t = (CTabHandle)NewHandleClear(sizeof(ColorTable) + 4 * sizeof(ColorSpec));
    int i;
    dark(&c);
    if (t) {
        (*t)->ctSize = 4;
        for (i = 0; i < 5; i++) (*t)->ctTable[i].value = (short)i;
        (*t)->ctTable[0].rgb = c;               /* the contents */
        SetWinColor(w, t);
    }
    RGBBackColor(&c);
    EraseRect(&w->portRect);
}

static void make_window(void) {
    Rect screen = qd.screenBits.bounds, r;
    int sw = screen.right - screen.left, sh = screen.bottom - screen.top, w, h;
    w = sw - 24 > 1280 ? 1280 : sw - 24;
    h = sh - 70 > 960 ? 960 : sh - 70;
    SetRect(&r, screen.left + (sw - w) / 2, screen.top + 44, screen.left + (sw - w) / 2 + w, screen.top + 44 + h);
    win = doc_win = NewCWindow(0, &r, "\pParlorNet Play", true, ZOOM_DOC_PROC, (WindowPtr)-1, true, 0);
    SetPort(win);
    dark_window(win);
}

/* ---- full screen ----
 * The program fills the screen with a window of its own that has no frame and no title bar, laid over the whole main
 * screen at the screen's size, and the menu bar is hidden while it is up. The display's mode is not changed. The Air's
 * OpenGL driver does not take aglSetFullScreen (its drawable kinds are windows and offscreens), and it watches the front
 * window, whether a menu is down and the window's visible region, which a frameless window over the whole screen keeps
 * the same. The menu bar is hidden the way programs have always done it: the bar's rectangle joins the gray region, which is
 * where windows may be, and the bar's height is 0. Both are put back when full screen ends, when the program is put in the
 * background and when it quits. */
/* the height of the menu bar, a low memory global (MBarHeight); the address goes through a variable so that it is not taken for a null pointer */
static short mbar_height(void) {
    volatile unsigned long where = 0x0BAA;
    return *(volatile short *)where;
}

/* The system's own HideMenuBar and ShowMenuBar, in InterfaceLib on Mac OS 9, found when full screen is first wanted. The
 * program does not move the menu bar's height and the gray region by hand: when it did, a program that was force quit while
 * it was full screen left the Finder with no menu bar. */
static void (*p_hide_menubar)(void);
static void (*p_show_menubar)(void);
static int menubar_looked;

static void find_menubar_calls(void) {
    ConnectionID lib;
    Ptr main_addr, where = 0;
    SymClass cls;
    Str255 err;
    if (menubar_looked) return;
    menubar_looked = 1;
    if (GetSharedLibrary("\pInterfaceLib", kPowerPCArch, kReferenceCFrag, &lib, &main_addr, err)) return;
    if (FindSymbol(lib, "\pHideMenuBar", &where, &cls) || !where) return;
    p_hide_menubar = (void (*)(void))where;
    where = 0;
    if (FindSymbol(lib, "\pShowMenuBar", &where, &cls) || !where) { p_hide_menubar = 0; return; }
    p_show_menubar = (void (*)(void))where;
}

/* Where the system has no call to hide the menu bar, it is hidden the way programs have always done it: the bar's rectangle
 * joins the gray region, where windows may be, and the bar's height is 0. */
static short saved_mbar;
static RgnHandle saved_gray;

static void set_mbar_height(short h) {
    volatile unsigned long where = 0x0BAA;
    *(volatile short *)where = h;
}

static void hide_menubar(void) {
    Rect bar;
    RgnHandle gray, bar_rgn;
    if (menubar_hidden) return;
    if (p_hide_menubar) {
        p_hide_menubar();
        menubar_hidden = 1;
        return;
    }
    saved_mbar = mbar_height();
    if (saved_mbar <= 0) return;
    SetRect(&bar, qd.screenBits.bounds.left, qd.screenBits.bounds.top, qd.screenBits.bounds.right, qd.screenBits.bounds.top + saved_mbar);
    gray = GetGrayRgn();
    saved_gray = NewRgn();
    bar_rgn = NewRgn();
    if (!saved_gray || !bar_rgn) {
        if (saved_gray) DisposeRgn(saved_gray);
        if (bar_rgn) DisposeRgn(bar_rgn);
        saved_gray = 0;
        return;
    }
    CopyRgn(gray, saved_gray);
    RectRgn(bar_rgn, &bar);
    UnionRgn(gray, bar_rgn, gray);
    DisposeRgn(bar_rgn);
    set_mbar_height(0);
    menubar_hidden = 1;
}

static void show_menubar(void) {
    if (!menubar_hidden) return;
    if (p_show_menubar) p_show_menubar();
    else {
        CopyRgn(saved_gray, GetGrayRgn());
        DisposeRgn(saved_gray);
        saved_gray = 0;
        set_mbar_height(saved_mbar);
        DrawMenuBar();
    }
    menubar_hidden = 0;
}

/* A program that was ended while it was full screen, with no chance to put the menu bar back, leaves its height at 0 and its
 * rectangle in the gray region. This puts them right when the program starts, so that starting it again brings the bar back. */
static void recover_menubar(void) {
    Rect bar;
    RgnHandle bar_rgn;
    if (mbar_height() > 0) return;
    SetRect(&bar, qd.screenBits.bounds.left, qd.screenBits.bounds.top, qd.screenBits.bounds.right, qd.screenBits.bounds.top + 20);
    bar_rgn = NewRgn();
    if (bar_rgn) {
        RectRgn(bar_rgn, &bar);
        DiffRgn(GetGrayRgn(), bar_rgn, GetGrayRgn());
        DisposeRgn(bar_rgn);
    }
    set_mbar_height(20);
}

/* Called when the program ends in any way that runs the C library's exit handlers */
static void menubar_exit(void) {
    show_menubar();
}

static void update_view_menu(void) {
    MenuHandle m = GetMenuHandle(MENU_VIEW);
    if (m) SetMenuItemText(m, VIEW_FULL, full ? "\pExit Full Screen (Option-Command-F)" : "\pEnter Full Screen (Option-Command-F)");
}

/* the window that fills the screen, made when it is first wanted */
static WindowPtr make_full_window(void) {
    Rect r = qd.screenBits.bounds;
    WindowPtr w = NewCWindow(0, &r, "\p", false, PLAIN_BOX_PROC, (WindowPtr)-1, false, 0);
    if (w) { SetPort(w); dark_window(w); }
    return w;
}

/* The program is done with one window and draws into the other. The context is attached to it and told, the core lays out
 * the screen again through pf_size, and a whole frame is drawn. */
static void use_window(WindowPtr w) {
    win = w;
    win_active = 1;
    pm_gl_attach(w);
    SetPort(w);
    read_view(&sent_view);
    sent_have = 1;
    pn_resize();
    want_frame();
}

static void set_fullscreen(int on) {
    if (on == full) return;
    if (on) {
        Rect r = qd.screenBits.bounds;
        find_menubar_calls();
        if (!full_win) full_win = make_full_window();
        if (!full_win) return;
        pm_trace("call", "full screen on: HideMenuBar, MoveWindow, SizeWindow, ShowWindow, SelectWindow, HideWindow");
        hide_menubar();
        if (!menubar_hidden) r.top += mbar_height();      /* if it could not be hidden, the menu bar stays, and the window is below it */
        MoveWindow(full_win, r.left, r.top, false);
        SizeWindow(full_win, r.right - r.left, r.bottom - r.top, false);
        pm_cursor_show();
        own_pointer = 0;
        ShowWindow(full_win);
        SelectWindow(full_win);
        HideWindow(doc_win);
        full = 1;
        use_window(full_win);
    } else {
        pm_cursor_show();
        own_pointer = 0;
        full = 0;
        pm_trace("call", "full screen off: HideWindow, ShowMenuBar, ShowWindow, SelectWindow");
        HideWindow(full_win);
        show_menubar();
        ShowWindow(doc_win);
        SelectWindow(doc_win);
        use_window(doc_win);
    }
    update_view_menu();
    pf_store_set("fullscreen", full ? "1" : "0");
}

/* The core can ask for this in the middle of a frame or an event, so the switch is made at the top of the event loop. */
void pf_fullscreen(int on) { fs_want = on ? 1 : 0; want_frame(); }
int pf_is_fullscreen(void) { return full; }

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
    case inMenuBar: pm_cursor_show(); own_pointer = 0; pm_cursor_system(PF_CUR_DEFAULT); adjust_menus(); pm_trace("call", "MenuSelect"); do_menu(MenuSelect(e->where)); break;
    case inSysWindow: SystemClick(e, w); break;
    case inDrag:
        limit = (*GetGrayRgn())->rgnBBox;
        pm_trace("call", "DragWindow");
        DragWindow(w, e->where, &limit);
        window_changed();
        break;
    case inGoAway: if (TrackGoAway(w, e->where)) running = 0; break;
    case inGrow: {
        Rect lim;
        long size;
        SetRect(&lim, 320, 240, 4000, 4000);
        pm_trace("call", "GrowWindow");
        size = GrowWindow(w, e->where, &lim);
        if (size) { SizeWindow(w, (short)(size & 0xFFFF), (short)(size >> 16), true); window_changed(); }
        break;
    }
    case inZoomIn: case inZoomOut:
        if (TrackBox(w, e->where, part)) {
            SetPort(w);
            pm_trace("call", "ZoomWindow");
            ZoomWindow(w, part, true);
            window_changed();
        }
        break;
    case inContent:
        /* FrontWindow is a floating window, such as the Control Strip, when one is up, so the click is judged by whether this window is active */
        if (!win_active) { pm_trace("call", "SelectWindow"); SelectWindow(w); break; }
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
    if ((e->modifiers & cmdKey) && (e->modifiers & shiftKey) && vk == VK_E) { write_events(); return; }      /* Command-Shift-E */
    if ((e->modifiers & cmdKey) && (e->modifiers & optionKey) && vk == VK_F) { fs_want = !full; return; }     /* Option-Command-F */
    if ((e->modifiers & cmdKey) && ch == '.' && full) { fs_want = 0; return; }                              /* Command-period leaves full screen */
    if (e->modifiers & cmdKey) {
        long r;
        pm_cursor_show();
        own_pointer = 0;
        adjust_menus();
        r = MenuKey((CharParameter)ch);
        if (r >> 16) { do_menu(r); return; }
    }
    k = pm_key(ch, vk, e->modifiers, &mods);
    if (k) {
        int used = pn_key(k, mods, 0);
        if (!used && k == PN_K_ESC && full) fs_want = 0;     /* Escape that the core did not use leaves full screen */
    }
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
        if (full) {                    /* another program has the menu bar while this one is in the background */
            if (resume) { pm_trace("call", "HideMenuBar"); hide_menubar(); want_frame(); }
            else { pm_cursor_show(); own_pointer = 0; pm_trace("call", "ShowMenuBar"); show_menubar(); }
        }
        if (resume) want_frame();
    }
}

/* ---- the ring of what happened (evlog.c) ---- */
void pm_trace(const char *kind, const char *text) { pm_evlog_add(TickCount(), kind, text); }
void pm_trace_repeat(const char *kind, const char *text) { pm_evlog_repeat(TickCount(), kind, text); }

static void trace_long(const char *kind, const char *fmt, long a, long b) {
    char t[100];
    snprintf(t, sizeof t, fmt, a, b);
    pm_trace(kind, t);
}

static const char *which_window(WindowPtr w) {
    return w == doc_win ? "the window" : w == full_win ? "the full screen window" : "another window";
}

/* ---- the driver's watch, made again here ----
 * Every 30 ms, at interrupt time as the driver does it, the program makes the driver's looks: the front window (WindowList),
 * whether a menu is down (TheMenu) and the size and bounding box of its window's visible region, against what they were at the
 * last swap. watch.c keeps the runs of looks that differed, with the name of the program that was running (CurApName). The
 * timer stops by itself when the program has not come round its event loop for ten seconds, and the loop starts it again. */
static TimerID watch_timer;
static volatile int watch_on, watch_started;
static volatile long loop_tick;             /* the tick when the event loop last came round */
static volatile int in_update;              /* between BeginUpdate and EndUpdate of the program's window */
static WindowPtr volatile watch_win;        /* the window whose region the driver compares, as at the last swap */

static long low_long(unsigned long a) { volatile unsigned long ad = a; return *(volatile long *)ad; }
static short low_short(unsigned long a) { volatile unsigned long ad = a; return *(volatile short *)ad; }

static void watch_arm(void);

static OSStatus watch_fire(void *p1, void *p2) {
    pm_view v;
    long now = low_long(0x16A);                     /* Ticks */
    WindowPtr w = watch_win;
    RgnHandle vis;
    (void)p1; (void)p2;
    if (!watch_on) return 0;
    if (now - loop_tick > 600) { watch_on = 0; return 0; }
    memset(&v, 0, sizeof v);
    v.front = low_long(0x9D6);                      /* WindowList */
    vis = w ? w->visRgn : 0;
    if (vis && *vis) {
        v.vis_size = (*vis)->rgnSize;
        v.vis_top = (*vis)->rgnBBox.top;
        v.vis_left = (*vis)->rgnBBox.left;
        v.vis_bottom = (*vis)->rgnBBox.bottom;
        v.vis_right = (*vis)->rgnBBox.right;
    }
    pm_watch_look(&watch, &v, low_short(0xA26) != 0, now, in_update ? PM_WATCH_IN_UPDATE : 0, (const unsigned char *)0x910);
    watch_arm();
    return 0;
}

static void watch_arm(void) {
    AbsoluteTime t = AddDurationToAbsolute(PM_WATCH_MS, UpTime());
    if (SetInterruptTimer(&t, watch_fire, 0, &watch_timer)) watch_on = 0;
}

/* After each swap: the window as the driver now compares it, and the timer running. */
static void watch_after_swap(void) {
    pm_view v;
    loop_tick = TickCount();
    read_view(&v);
    watch_win = win;
    pm_watch_baseline(&watch, &v);
    if (!watch_on) {
        watch_on = 1;
        watch_started = 1;
        watch_arm();
    }
}

static void watch_stop(void) {
    if (watch_on) {
        watch_on = 0;
        CancelTimer(watch_timer, 0);
    }
}

/* The runs of looks that ended, into the ring of events. */
static void watch_drain(void) {
    pm_watch_run r;
    char t[200];
    while (pm_watch_next(&watch, &r)) {
        pm_watch_run_text(&r, t, sizeof t);
        pm_evlog_add(r.start, "watch", t);
    }
}

/* Written next to the program, or in the Preferences folder when that is not allowed, as "Play Events.txt", a SimpleText file. */
static void write_events(void) {
    static char buf[90000];
    long n, w;
    FSSpec spec;
    ProcessSerialNumber psn = {0, kCurrentProcess};
    ProcessInfoRec info;
    FSSpec app;
    short ref, vref;
    long dir;
    OSErr e = fnfErr;
    watch_drain();
    n = pm_evlog_text(buf, sizeof buf);
    memset(&info, 0, sizeof info);
    info.processInfoLength = sizeof info;
    info.processAppSpec = &app;
    if (!GetProcessInformation(&psn, &info)) {
        e = FSMakeFSSpec(app.vRefNum, app.parID, "\pPlay Events.txt", &spec);
        if (e == noErr || e == fnfErr) {
            if (e == fnfErr) e = FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
            if (!e) e = FSpOpenDF(&spec, fsRdWrPerm, &ref);
        }
    }
    if (e && !FindFolder(-32768, kPreferencesFolderType, true, &vref, &dir)) {
        e = FSMakeFSSpec(vref, dir, "\pPlay Events.txt", &spec);
        if (e == noErr || e == fnfErr) {
            if (e == fnfErr) e = FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
            if (!e) e = FSpOpenDF(&spec, fsRdWrPerm, &ref);
        }
    }
    events_note = TickCount();
    perf_shown[0] = 0;
    if (e) { events_written = -1; SysBeep(1); return; }
    w = n;
    SetEOF(ref, 0);
    e = FSWrite(ref, &w, buf);
    SetEOF(ref, w);
    FSClose(ref);
    FlushVol(0, spec.vRefNum);
    events_written = e ? -1 : 1;
    if (e) SysBeep(1);
}

static void handle(EventRecord *e) {
    switch (e->what) {
    case mouseDown: trace_long("mouse down", "at %ld,%ld on the screen", e->where.h, e->where.v); mouse_down(e); break;
    case mouseUp: trace_long("mouse up", "at %ld,%ld on the screen", e->where.h, e->where.v); mouse_up(e); break;
    case keyDown: case autoKey:
        trace_long("key", "key code %ld, modifiers %lx", (e->message & keyCodeMask) >> 8, e->modifiers);
        key_down(e);
        break;
    case updateEvt: {
        WindowPtr w = (WindowPtr)e->message;
        char t[100];
        BeginUpdate(w);
        if (w == win) in_update = 1;
        {
            RgnHandle v = w->visRgn;       /* during BeginUpdate this is what is to be drawn again */
            if (v && *v)
                snprintf(t, sizeof t, "%s, BeginUpdate, to draw %d,%d to %d,%d", which_window(w), (*v)->rgnBBox.left, (*v)->rgnBBox.top,
                         (*v)->rgnBBox.right, (*v)->rgnBBox.bottom);
            else snprintf(t, sizeof t, "%s, BeginUpdate", which_window(w));
            pm_trace("update", t);
        }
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
        in_update = 0;
        pm_trace("call", "EndUpdate");
        if (w == win) redraw_after_system();
        break;
    }
    case activateEvt: {
        char t[100];
        snprintf(t, sizeof t, "%s %s", which_window((WindowPtr)e->message), (e->modifiers & activeFlag) ? "activated" : "deactivated");
        pm_trace("activate", t);
        if ((WindowPtr)e->message == win) {
            win_active = (e->modifiers & activeFlag) != 0;
            if (!win_active) { pm_cursor_show(); own_pointer = 0; }
            redraw_after_system();
        }
        break;
    }
    case osEvt: {
        int kind = (int)((e->message >> 24) & 0xFF);
        if (kind == SUSPEND_RESUME) pm_trace("os event", (e->message & RESUME_FLAG) ? "resume" : "suspend");
        else if (kind == 0xFA) pm_trace_repeat("os event", "mouse moved");
        else trace_long("os event", "kind %ld", kind, 0);
        os_event(e);
        break;
    }
    case kHighLevelEvent: {
        char t[100];
        unsigned long c = (unsigned long)e->message, id = ((unsigned long)(unsigned short)e->where.v << 16) | (unsigned short)e->where.h;
        snprintf(t, sizeof t, "class %c%c%c%c, id %c%c%c%c", (int)(c >> 24), (int)(c >> 16) & 0xFF, (int)(c >> 8) & 0xFF, (int)c & 0xFF,
                 (int)(id >> 24), (int)(id >> 16) & 0xFF, (int)(id >> 8) & 0xFF, (int)id & 0xFF);
        pm_trace("high level", t);
        AEProcessAppleEvent(e);
        break;
    }
    default: trace_long("event", "what %ld", e->what, 0); break;
    }
}

/* The pointer moves are found by asking where it is, since the system sends no event for a move. */
static void poll_mouse(void) {
    Point g, p;
    WindowPtr over;
    int own, sys, inside;
    GetMouse(&g);
    LocalToGlobal(&g);
    to_local(g, &p);
    over = 0;
    if (in_front && FindWindow(g, &over) != inContent) over = 0;
    /* With the window copy the system's pointer is used, with the shape the core asks for over the contents and the arrow
     * elsewhere; it is left alone while the program is in the background. Otherwise the program draws its own. */
    sys = pm_gl_present() == PM_PRESENT_WINDOW;
    inside = pm_own_pointer(in_front, win_active, over == win);
    own = !sys && inside;
    if (sys) {
        if (!in_front) pm_cursor_forget();
        else pm_cursor_system(win_active && over == win ? cursor_shape : PF_CUR_DEFAULT);
    }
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
    if (!button_down && inside && Button()) {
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
        if (fs_want >= 0) { int w = fs_want; fs_want = -1; set_fullscreen(w); }
        if (WaitNextEvent(everyEvent, &e, need_frame ? 0 : 2, 0)) {
            /* every event that is waiting is handled before the next frame, which can take a while on a slow card */
            do handle(&e); while (running && WaitNextEvent(everyEvent, &e, 0, 0));
        } else pm_evlog_null();
        loop_tick = TickCount();
        if (watch_started && !watch_on) { watch_on = 1; watch_arm(); }     /* the timer stopped while the loop did not come round */
        watch_drain();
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
            {
                double s0 = pf_now_ms(), s1;
                pm_gl_swap();
                s1 = pf_now_ms();
                if (counted && swap_end_ms >= 0) {
                    double gap = s0 - swap_end_ms;
                    gap_last = gap;
                    if (gap < gap_min) gap_min = gap;
                    if (gap > gap_max) gap_max = gap;
                    if (gap < 17) swaps_quick++;           /* less than a tick after the one before */
                }
                if (counted && s1 - s0 > swap_long) swap_long = s1 - s0;
                if (counted && s1 - s0 >= 33) swaps_waited++;   /* the swap took two ticks or more: it waited for the frame before it */
                swap_end_ms = s1;
            }
            watch_after_swap();
            if (counted) {                         /* one swap, one frame */
                perf_frames++;
                perf_ms += microseconds() - t0;
            }
        }
        perf_tick(now);
        show_debug(now);
    }
}

/* ---- the screen's color depth ----
 * OpenGL draws in thousands or millions of colors. When the main screen is at 256 colors or fewer, the program changes it to
 * thousands of colors (or millions, if that is all the screen has) for as long as it runs, and puts back the depth it found
 * when it quits. The depth it found is kept in the preferences while the screen is changed, so that a program that ended
 * without putting it back puts it back at the end of its next run. HasDepth and SetDepth are found in InterfaceLib when the
 * program starts. */
static short (*p_has_depth)(GDHandle, short, short, short);
static OSErr (*p_set_depth)(GDHandle, short, short, short);
static int screen_was;                  /* the depth to put back at the end, or 0 */

static int screen_bits(void) {
    GDHandle gd = GetMainDevice();
    return gd && (*gd)->gdPMap ? (*(*gd)->gdPMap)->pixelSize : 0;
}

static void screen_restore(void) {
    char t[100];
    if (!screen_was || !p_set_depth) return;
    if (screen_bits() != screen_was) {
        OSErr e = p_set_depth(GetMainDevice(), (short)screen_was, 1, 1);
        snprintf(t, sizeof t, "put back %d-bit, %s", screen_was, e ? "it could not be" : "done");
        pm_trace("screen", t);
    }
    screen_was = 0;
    pf_store_set("screendepth", 0);
}

/* 1 when the screen can be drawn on; 0 after it said what to do */
static int screen_ready(void) {
    ConnectionID lib;
    Ptr main_addr, where = 0;
    SymClass cls;
    Str255 err;
    int bits = screen_bits(), want, has16 = 0, has32 = 0;
    char v[8], t[100];
    if (!GetSharedLibrary("\pInterfaceLib", kPowerPCArch, kReferenceCFrag, &lib, &main_addr, err)) {
        if (!FindSymbol(lib, "\pHasDepth", &where, &cls) && where) p_has_depth = (short (*)(GDHandle, short, short, short))where;
        where = 0;
        if (!FindSymbol(lib, "\pSetDepth", &where, &cls) && where) p_set_depth = (OSErr (*)(GDHandle, short, short, short))where;
    }
    if (pf_store_get("screendepth", v, sizeof v) > 0) screen_was = atoi(v);      /* a run that did not put it back */
    if (screen_was == bits) { screen_was = 0; pf_store_set("screendepth", 0); }
    if (p_has_depth) {
        has16 = p_has_depth(GetMainDevice(), 16, 1, 1) != 0;
        has32 = p_has_depth(GetMainDevice(), 32, 1, 1) != 0;
    }
    want = pm_screen_plan(bits, has16 && p_set_depth, has32 && p_set_depth);
    snprintf(t, sizeof t, "found %d-bit (%s); thousands %s, millions %s", bits, pm_screen_name(bits), has16 ? "possible" : "not possible",
             has32 ? "possible" : "not possible");
    pm_trace("screen", t);
    if (want < 0) { alert(ALERT_ERROR, PM_NEEDS_COLORS, ""); return 0; }
    if (want > 0) {
        if (!screen_was) {
            snprintf(v, sizeof v, "%d", bits);
            pf_store_set("screendepth", v);
            screen_was = bits;
        }
        if (p_set_depth(GetMainDevice(), (short)want, 1, 1) || screen_bits() < 16) {
            pm_trace("screen", "the change to thousands of colors failed");
            screen_restore();
            alert(ALERT_ERROR, PM_NEEDS_COLORS, "");
            return 0;
        }
        snprintf(t, sizeof t, "changed to %d-bit for this run", want);
        pm_trace("screen", t);
    }
    pm_screen_text(screen_bits(), screen_was, screen_line, sizeof screen_line);
    return 1;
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
    /* The stack is what the system gives a program by default, about 32K, unless the program asks for more. Apple's
     * software renderer and QuickDraw's drawing of TrueType text into an offscreen world, under the core's own drawing,
     * go deeper than that, and a stack that runs over writes into the top of the heap. The heap's limit is moved down by
     * 512K, which is the stack's room, before the heap is made as large as it can be. */
    SetApplLimit(GetApplLimit() - STACK_ROOM);
    MaxApplZone();
    AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(ae_quit), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, NewAEEventHandlerUPP(ae_ignore), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments, NewAEEventHandlerUPP(ae_ignore), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEPrintDocuments, NewAEEventHandlerUPP(ae_ignore), 0, false);
    pm_prefs_load();
    atexit(menubar_exit);
    atexit(watch_stop);
    recover_menubar();
    {
        char v[8];
        perf_on = pf_store_get("framerate", v, sizeof v) > 0 ? v[0] != '0' : 1;     /* on, in this build, until it is turned off */
    }
    make_menus();
    if (!pm_gl_load()) { alert(ALERT_ERROR, pm_gl_error(), ""); return 1; }
    atexit(screen_restore);
    if (!screen_ready()) return 1;
    if (!pm_ot_start()) { alert(ALERT_ERROR, "Open Transport is not available on this Mac, so Play cannot reach a parlor.", ""); return 1; }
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
    {
        char v[8];
        if (pf_store_get("fullscreen", v, sizeof v) > 0 && v[0] == '1') set_fullscreen(1);     /* as it was left */
    }
    pm_trace("start", PN_VERSION);
    run();
    watch_stop();
    pm_cursor_show();
    InitCursor();                        /* the arrow, whatever shape the program gave the pointer */
    show_menubar();                      /* the menu bar is back before the program ends, in full screen or not */
    pm_conn_close();
    pm_sound_stop();
    pm_gl_close();
    screen_restore();
    pm_trace("quit", "");
    write_events();
    pm_ot_stop();
    return 0;
}
