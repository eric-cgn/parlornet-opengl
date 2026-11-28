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

typedef struct { float x, y, w, h; } ui_rect;

/* A text field's contents, kept by the screen that owns it. */
#define UI_FIELD_MAX 160
typedef struct {
    char text[UI_FIELD_MAX];
    int caret;
    int max;                    /* the longest text, at most UI_FIELD_MAX - 1 */
    int kind;                   /* 0 text, 1 an email address */
} ui_field_t;

int ui_id(const char *name, int n);     /* an id from a name and a number */

void ui_begin(void);            /* after gx_begin */
void ui_end(void);              /* the focus ring and a toast, over everything */
float ui_scale(void);           /* how much larger than the base the interface is drawn (big screens) */

/* Widgets. Each returns 1 when it was clicked, or pressed with Enter or Space while it had the focus. */
int ui_button(int id, float x, float y, float w, float h, const char *label, int kind, int enabled);
int ui_icon_button(int id, float x, float y, float size, int icon, const char *label, int badge);
int ui_check(int id, float x, float y, float w, const char *label, int on);
/* a name the player can click (a link) */
int ui_link(int id, float x, float y, const char *text, float size);
/* A text field. Returns 1 when Enter was pressed in it. */
int ui_field(int id, float x, float y, float w, float h, ui_field_t *f, const char *placeholder, const char *label);
void ui_field_set(ui_field_t *f, const char *text);

/* text that wraps: draws it from (x, y) as lines of at most w points and returns its height; draw 0 only measures */
float ui_para(const char *text, float x, float y, float w, float size, int weight, unsigned color, int draw);

/* A list that scrolls: returns the offset to add to its contents' y; between begin and end its contents are drawn
 * clipped. content_h is the contents' height. */
float ui_scroll_begin(int id, float x, float y, float w, float h, float content_h);
void ui_scroll_end(void);

/* A modal: the screen dims and a card w by h comes up in the middle, with its title and a close button. Returns
 * the card's inside. Escape or the close button sets *closed. Everything drawn until ui_modal_end() is on it, and
 * only it takes input. */
ui_rect ui_modal_begin(int id, float w, float h, const char *title, int *closed);
void ui_modal_end(void);

/* the board's rectangle: pointer events over it go to the handler, in points from the surface's top left */
typedef void (*ui_board_fn)(int kind, float x, float y, int id, int touch, int mods);
void ui_board(int id, float x, float y, float w, float h, ui_board_fn fn);

/* a note at the bottom of the screen for a few seconds, also spoken */
void ui_toast(const char *text, int good);

/* focus */
int ui_focused(void);           /* the id with the keyboard focus, or 0 */
void ui_focus(int id);          /* gives the focus to id (0: none), as if Tab reached it */
int ui_board_has_focus(void);

/* input, from the platform's events through pn_main.c; each returns 1 if the interface used it */
int ui_pointer(int kind, float x, float y, int id, int touch, int mods);
int ui_wheel(float x, float y, float dx, float dy);
int ui_key(int key, int mods, int intext);
void ui_text_input(const char *value, int caret);

#endif
