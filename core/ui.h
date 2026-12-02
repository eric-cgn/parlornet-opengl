/* ParlorNet Play's core: the interface's widgets, drawn with gfx.h. Each frame the screens draw their buttons,
 * fields and lists again, and each widget leaves a hit box behind. Input between frames is matched against the
 * last frame's boxes: a click or a key marks a widget, and the widget says so when it is drawn next, so the screen
 * that drew it acts on it then. Keyboard focus moves among the widgets with Tab, and a screen reader hears each
 * one's name as the focus reaches it. */
#ifndef PN_UI_H
#define PN_UI_H

/* the colors */
#define UI_BG 0x14171b
#define UI_CARD 0x1f242a
#define UI_CARD2 0x262c33
#define UI_LINE 0x343c46
#define UI_INK 0xeef0f2
#define UI_MUTED 0xa3adb8
#define UI_ACCENT 0xe3a83c
#define UI_ACCENT2 0xf3c56b
#define UI_ACCENT_INK 0x1d1505
#define UI_OK 0x6cc497
#define UI_DANGER 0xea6d62
#define UI_FOCUS 0xffd27a
#define UI_HEAD 0xf6e7c8

/* kinds of button */
#define UI_PLAIN 0
#define UI_PRIMARY 1
#define UI_DANGER_B 2
#define UI_QUIET 3              /* text only, no box */
#define UI_ON 4                 /* a choice that is chosen */
#define UI_SMALL 5              /* small and quiet, for what is seldom wanted, such as Resign */
#define UI_HIT 6                /* draws nothing: a place to press over something drawn already */

typedef struct { float x, y, w, h; } ui_rect;

/* A text field's contents, kept by the screen that owns it. */
#define UI_FIELD_MAX 160
typedef struct {
    char text[UI_FIELD_MAX];
    int caret;
    int max;                    /* the longest text, at most UI_FIELD_MAX - 1 */
    int kind;                   /* 0 text, 1 an email address, 2 a password (shown as dots), 3 a chat line */
} ui_field_t;

int ui_id(const char *name, int n);     /* an id from a name and a number */

void ui_begin(void);            /* after gx_begin */
void ui_end(void);              /* the focus ring and a toast, over everything */
float ui_scale(void);           /* how much larger than the base the interface is drawn (big screens) */

/* Widgets. Each returns 1 when it was clicked, or pressed with Enter or Space while it had the focus. */
int ui_button(int id, float x, float y, float w, float h, const char *label, int kind, int enabled);
int ui_icon_button(int id, float x, float y, float size, int icon, const char *label, int badge);
/* A button for something not available here: it looks disabled, shows note while the pointer rests on it, and
 * returns 1 when pressed, so the screen can say more. With show 0 it draws only its box, for a screen that draws
 * what is in it; label is still what a screen reader hears. */
int ui_button_off(int id, float x, float y, float w, float h, const char *label, int show, const char *note);
/* a note by the box (x, y, w, h), over everything, for this frame */
void ui_tip(const char *note, float x, float y, float w, float h);
int ui_check(int id, float x, float y, float w, const char *label, int on);
int ui_check_h(int id, float x, float y, float w, float h, const char *label, int on);
/* a name the player can click (a link) */
int ui_link(int id, float x, float y, const char *text, float size);
int ui_link_quiet(int id, float x, float y, const char *text, float size, int show);
/* A text field. Returns 1 when Enter was pressed in it. */
int ui_field(int id, float x, float y, float w, float h, ui_field_t *f, const char *placeholder, const char *label);
void ui_field_set(ui_field_t *f, const char *text);

/* A slider from min to max: the pointer or the arrow keys set *value. Returns 1 when it changed. */
int ui_slider(int id, float x, float y, float w, float h, const char *label, int *value, int min, int max);

/* text that wraps: draws it from (x, y) as lines of at most w points and returns its height; draw 0 only measures */
float ui_para(const char *text, float x, float y, float w, float size, int weight, unsigned color, int draw);
/* Text that wraps, in segments: a segment with a link id is a name the player can press. Returns the height, and
 * sets *pressed to the segment pressed (or leaves it). */
typedef struct { const char *text; int link; unsigned color; int weight; } ui_seg;
float ui_rich(const ui_seg *segs, int n, float x, float y, float w, float size, int draw, int *pressed);

/* A list that scrolls: returns the offset to add to its contents' y; between begin and end its contents are drawn
 * clipped. content_h is the contents' height.
 *
 * Every area scrolls the way a touch screen does. While the pointer drags, the contents follow it. When it lets go the
 * contents go on with the speed they had, and friction slows them until they stop. A wheel and the keys move the contents in
 * eased steps. The motion goes by the platform's clock, so the frame rate does not change where it ends, and frames are
 * asked for (pf_redraw) only while something moves. A press on moving contents stops them. */
float ui_scroll_begin(int id, float x, float y, float w, float h, float content_h);
/* The same, with flags. UI_SCROLL_FOLLOW is for a log that grows at its end: the area shows its newest line when it is
 * new on the screen and when lines are added, unless the player has scrolled up to read, and then it leaves the contents
 * where they are and shows a New messages mark that takes the player to the end. The player follows the end again by
 * scrolling to it. */
#define UI_SCROLL_FOLLOW 1
float ui_scroll_begin_ex(int id, float x, float y, float w, float h, float content_h, int flags);
void ui_scroll_end(void);
void ui_scroll_info(int id, float *y, float *max, float *h);
void ui_scroll_to(int id, float y);
int ui_scroll_key(int id, int key, float step);
/* tells an area that follows its end that something was added there; call it before ui_scroll_begin_ex */
void ui_scroll_news(int id);
/* takes an area that follows its end to it, and has it follow again */
void ui_scroll_stick(int id);
/* 1 while some area moves by itself, and frames are being asked for */
int ui_scroll_moving(void);
/* for the tests: where each area drawn in the last frame is scrolled to, as lines "scroll id y max" in tenths of a point */
int ui_scroll_spots(char *out, int size);
void ui_scroll_label(int id, const char *label);
float ui_mono(const ui_seg *segs, int n, float x, float y, float size, int draw, int *pressed);
/* clips what is drawn to the box, inside the clip already set (a list that scrolls), until ui_unclip() */
void ui_clip(float x, float y, float w, float h);
void ui_unclip(void);

/* A modal: the screen dims and a card w by h comes up in the middle, with its title and a close button. Returns
 * the card's inside. Escape or the close button sets *closed. Everything drawn until ui_modal_end() is on it, and
 * only it takes input. */
ui_rect ui_modal_begin(int id, float w, float h, const char *title, int *closed);
void ui_modal_end(void);
void ui_raise(void);
void ui_lower(void);

/* the board's rectangle: pointer events over it go to the handler, in points from the surface's top left */
typedef void (*ui_board_fn)(int kind, float x, float y, int id, int touch, int mods);
void ui_board(int id, float x, float y, float w, float h, ui_board_fn fn);

/* a note at the bottom of the screen for a few seconds, also spoken */
void ui_toast(const char *text, int good);
/* the pointer's shape over the board, for this frame (PF_CUR_) */
void ui_cursor(int shape);
/* what the board says it is, for a screen reader */
void ui_board_label(int id, const char *label);

/* focus */
int ui_focused(void);           /* the id with the keyboard focus, or 0 */
void ui_focus(int id);          /* gives the focus to id (0: none), as if Tab reached it */
void ui_focus_quiet(int id);    /* the same, without saying its name */
int ui_board_has_focus(void);
int ui_typing(void);            /* a text field has the platform's text input */
void ui_unfocus_field(void);    /* the text field lets the platform's input go */
/* a screen reader reached the widget id (press 0) or pressed it (press 1) */
void ui_mirror(int id, int press);
/* the boxes of the top layer's buttons, sliders and board, one per line as "g|b|s x y w h label" (for the tests) */
int ui_layout(char *out, int size);

/* input, from the platform's events through pn_main.c; each returns 1 if the interface used it */
int ui_pointer(int kind, float x, float y, int id, int touch, int mods);
int ui_wheel(float x, float y, float dx, float dy);
int ui_key(int key, int mods, int intext);
void ui_text_input(const char *value, int caret);

#endif
