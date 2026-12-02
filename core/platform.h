/* ParlorNet Play: the platform interface. The core (core/) reaches the machine it runs on only through what this
 * file and pn_gl.h declare, and the platform reaches the core only through the pn_* entry points at the end. A
 * platform is web/ (WebAssembly in a browser, with JavaScript glue), macos9/ (a native Mac OS 9 program) or
 * windows/. Drawing is OpenGL 1.1's core, through the real gl* names (pn_gl.h). Everything else a
 * platform does is here.
 *
 * Some features exist on one platform only. pf_has() says whether this platform has one, and the core leaves out
 * what it lacks. */
#ifndef PN_PLATFORM_H
#define PN_PLATFORM_H

/* ---- what this platform has ---------------------------------------------------------------------------------- */
#define PF_CREDENTIALS   0x01   /* a sign-in form of the platform's own, for password managers (the web) */
#define PF_PUSH          0x02   /* notifications while the program is closed (the web) */
#define PF_ROUTE         0x04   /* an address for each screen, such as #/table/12 (the web) */
#define PF_SESSION       0x08   /* a session the platform keeps between runs, resumed with SESSION (the web) */
#define PF_FULLSCREEN    0x10   /* a full-screen mode to turn on and off */
#define PF_LINKS         0x20   /* opening an address in another program (a browser) */
#define PF_FILES         0x40   /* files the parlor serves beside the program, such as its color presets (the web) */
#define PF_TEXT          0x80   /* a native text input (pf_text_begin): the keyboard, selection, paste and composition are the platform's */
#define PF_SCROLL_BY_HAND 0x100 /* a pointer with no wheel: pressing in a scroll area and dragging scrolls it, and the arrow keys, Page Up, Page Down, Home and End scroll the area under the pointer */
int pf_has(int feature);

/* ---- the drawing surface ------------------------------------------------------------------------------------------ */
/* Its size in points (CSS pixels on the web), and device pixels to one point. GL's viewport is in device
 * pixels. */
void pf_size(int *w, int *h, float *scale);
/* Asks for pn_frame() to be called soon, once. */
void pf_redraw(void);

/* ---- the clock ---------------------------------------------------------------------------------------------------- */
double pf_now_ms(void);         /* milliseconds, from any start */
/* pn_timer(id) is called after ms milliseconds, once; another pf_timer with the same id replaces it. */
void pf_timer(int id, int ms);

/* ---- the connection: one byte stream to the parlor -----------------------------------------------------------------
 * pf_conn_open starts connecting; the platform then calls pn_conn_up(), gives every byte it receives to
 * pn_conn_bytes(), and calls pn_conn_down() when it closes. pf_conn_send sends one request line; the platform adds
 * the line ending its connection needs (none on a WebSocket, where each line is a message). On the parlor's native
 * port, the platform first sends the opening line PARLORNET/1 with a line ending, and then ends each line it sends
 * with the same ending (docs/protocol.md, Connecting, in the server's repository). A line may hold TABs. */
void pf_conn_open(void);
void pf_conn_send(const char *line);
void pf_conn_close(void);
int pf_conn_open_now(void);

/* ---- storage: small values kept between runs ---------------------------------------------------------------------- */
/* Copies the value of key into out (at most size bytes with its NUL); returns its length, or -1 if it is not set. */
int pf_store_get(const char *key, char *out, int size);
void pf_store_set(const char *key, const char *value);   /* value 0 removes it */

/* ---- sound ---------------------------------------------------------------------------------------------------------- */
#define PF_SND_PLACE 1
#define PF_SND_FLIP 2
#define PF_SND_TILE 3
#define PF_SND_DICE 4
#define PF_SND_TURN 5
#define PF_SND_END 6
#define PF_SND_BAD 7
#define PF_SND_CHAT 8
void pf_sound(int which);

/* ---- the pointer's shape over the surface, where the platform has one ---------------------------------------------- */
#define PF_CUR_DEFAULT 0        /* the arrow: over plain things and over nothing */
#define PF_CUR_POINTER 1        /* the pointing hand: over what is pressed, such as a button, a link, a check box or a square. A platform may draw the arrow */
#define PF_CUR_GRAB 2           /* the open hand: over something to drag */
#define PF_CUR_GRABBING 3       /* the closed hand: dragging it, or holding a piece that was picked up */
#define PF_CUR_AIM 4            /* the crosshair: aiming */
#define PF_CUR_TEXT 5           /* the I-beam: over a text field */
void pf_cursor(int shape);

/* ---- full screen ------------------------------------------------------------------------------------------------------- */
void pf_fullscreen(int on);
int pf_is_fullscreen(void);

/* ---- typing: native text entry ----------------------------------------------------------------------------------------
 * A text field is drawn by the core, but with PF_TEXT the platform owns the typing: it puts its own text input over the
 * field, takes the keyboard (a phone's on-screen one among them), the input method, selection and paste, and tells
 * the core what the text is. The core draws the text and the caret from what it is told and never composes keys.
 *   pf_text_begin  opens the input over the field's rectangle (points on the surface) with the field's text, the longest
 *                  text it may take, and what the field is for. A tap on the field calls it while the tap is being
 *                  handled, so a platform that only gives its keyboard to a focus made then can do that.
 *   pn_text        the platform's call as the text changes: the whole text and the caret's place in bytes. Composition
 *                  that has not been settled is reported too, as the text the player sees.
 *   pn_key         Return in the input is pn_key(PN_K_ENTER, mods, 1): the text is committed. Escape is pn_key(PN_K_ESC,
 *                  mods, 1): the input is cancelled. A 1 as the third argument says the key came from the input.
 *   pf_text_place  moves the input, when the field moved or the surface did (a keyboard took part of it).
 *   pf_text_end    takes the input away.
 * kind: 0 a line of text, 1 an email address, 2 a password or a code, which the core shows as dots, 3 a chat line,
 * which the platform may give a Send key. Without PF_TEXT the core takes printable keys, the editing keys and Return
 * from pn_key itself and edits the field by them, with no selection, no paste and no composition. */
void pf_text_begin(const char *value, int kind, int max, const char *label, int x, int y, int w, int h);
void pf_text_place(int x, int y, int w, int h);
void pf_text_end(void);

/* ---- what a screen reader says ---------------------------------------------------------------------------------------- */
void pf_say(const char *text);          /* spoken politely, after what is being said */
void pf_label(const char *text);        /* what the surface shows, for a reader that asks */
/* The widgets a reader can reach on the surface, after each frame that changed them: one line for each, "id kind
 * label", kind b a button, l a link, f a text field, c a check box that is off and C one that is on, and t a region of text that scrolls, whose label is the start of the text. A platform with a
 * reader of its own keeps a hidden copy of them and calls pn_mirror(id, 0) when the reader reaches one and
 * pn_mirror(id, 1) when it presses one. */
void pf_mirror(const char *items);

/* ---- text: the glyphs of one size and weight, rasterized once by the platform -----------------------------------------
 * The platform draws the count characters codes[] (Unicode) at px device pixels high, in the face (PF_SANS for the
 * text, PF_SERIF for headings, PF_MONO for the message of the day) and weight (400, 600 or 700) into mask, an 8-bit coverage image w pixels wide, laid
 * out in rows of cells cell_h high from the top. For each it gives the cell's place (x, y) and width cw in pixels,
 * and its advance in pixels * 64. Returns how many rows of pixels it used, or -1 if they don't fit in max_h. */
#define PF_SANS 0
#define PF_SERIF 1
#define PF_MONO 2               /* a fixed-pitch face: every glyph has the same advance. The message of the day is drawn in it, in columns. */
int pf_glyphs(int px, int face, int weight, const unsigned *codes, int count, unsigned char *mask, int w, int max_h,
              int cell_h, int *x, int *y, int *cw, int *adv64);

/* ---- links (PF_LINKS) ------------------------------------------------------------------------------------------------ */
void pf_open_url(const char *url);

/* ---- what the platform was told about this parlor --------------------------------------------------------------------
 * Copies the value of name into out and returns its length, or -1 when the platform has none: "classic", the address
 * of the parlor's classic pages, and "terms", the address of its terms page (both with PF_LINKS: a platform that has none
 * of them has the core ask the server with SERVICES, and "classic_fallback" and "terms_fallback" are what the platform
 * uses where the server says nothing; "host" is the name of the parlor the program connects to, with which the core makes
 * the classic address from the server's HTTP port); "motion", "reduce" when the system asks for less motion; "detail", the graphics detail a
 * new player starts at ("low" or "high"); "large", "on" when Large textures start on; "stay", "on" when Stay signed in
 * starts checked. A player's own choice, once it is stored, comes before all three. */
int pf_param(const char *name, char *out, int size);

/* ---- files from the parlor (PF_FILES) -------------------------------------------------------------------------------
 * pf_fetch asks for a file the parlor serves beside the program, such as "palette.json"; the platform answers with
 * pn_fetched(id, body, n), n being -1 when it could not get it. */
void pf_fetch(int id, const char *path);

/* ---- the sign-in form (PF_CREDENTIALS) ---------------------------------------------------------------------------------
 * A form of the platform's own over the surface, at the places the core draws its fields, so a password manager
 * can fill it and offer to save what was typed. kind: PF_CRED_SIGNIN (name and current password), PF_CRED_NEW
 * (a new password, with the name for the manager), PF_CRED_SECRET (a code or a password the server sent),
 * PF_CRED_CURRENT (the current password, with the name for the manager). The platform calls pn_cred_submit(name,
 * secret) when it is sent, and pn_cred_cancel() on Escape. A PF_CRED_SIGNIN form also holds the Stay signed in
 * check box, between the password and the button, which the core draws and the platform's own check box covers. The
 * platform keeps it in step with the core's stored "stay" setting ("on" or "off", and without one the box is as pf_param("stay") says), and calls pn_cred_stay(on) when
 * the box changes and again just before pn_cred_submit, so a manager's sign-in uses the box as it is. */
#define PF_CRED_SIGNIN 1
#define PF_CRED_NEW 2
#define PF_CRED_SECRET 3
#define PF_CRED_CURRENT 4
void pf_cred_open(int kind, const char *name, const char *label, const char *button);
void pf_cred_place(int field, int x, int y, int w, int h);      /* field 0 the name, 1 the secret, 2 the button, 3 the Stay signed in box */
void pf_cred_close(void);

/* ---- the address of each screen (PF_ROUTE) ------------------------------------------------------------------------------ */
void pf_route_get(char *out, int size);
void pf_route_set(const char *route, int replace);

/* ---- the session (PF_SESSION): the platform keeps the server's session handle between runs ----------------------------- */
void pf_session_keep(const char *handle);
void pf_session_forget(void);

/* ---- notifications (PF_PUSH) ---------------------------------------------------------------------------------------------
 * pf_push_state answers through pn_push_state(state, kinds): 0 not offered here, 1 off, 2 on, 3 blocked,
 * 4 needs Play on the Home Screen. pf_push_on and pf_push_off answer the same way, or with pn_push_error(text). */
void pf_push_state(void);
void pf_push_on(const char *kinds);
void pf_push_off(void);
void pf_push_kinds(const char *kinds);

/* ---- what this client says it is (IDENTIFY PROGRAM and IDENTIFY MACHINE) ---------------------------------------------------------------- */
void pf_client(char *prog, int psize, char *mach, int msize);

/* ---- the core's entry points, called by the platform -------------------------------------------------------------------- */
void pn_start(void);                    /* once, after the platform is ready */
void pn_frame(void);                    /* draw the surface */
void pn_invalidate(void);               /* the screen no longer shows what the core drew (uncovered, moved, lost): the next frame draws all of it.
                                           Only a platform whose pf_param("keep") is "1" needs it. */
void pn_timer(int id);
void pn_conn_up(void);
void pn_conn_bytes(const char *bytes, int n);
void pn_conn_down(void);
void pn_readout(const char *text);      /* lines of small text for the top right corner of every frame, kept until the next call; "" takes it away. The web never calls it. */
void pn_conn_note(const char *text);    /* what the platform is doing about the connection ("Looking up the parlor"), said on the connect screen while it is up */
/* Pointer events, in points: kind PN_DOWN, PN_MOVE, PN_UP, PN_CANCEL, PN_LEAVE; id tells fingers apart; touch is
 * 1 for a finger or a pen. */
#define PN_DOWN 1
#define PN_MOVE 2
#define PN_UP 3
#define PN_CANCEL 4
#define PN_LEAVE 5
void pn_pointer(int kind, float x, float y, int id, int touch, int mods);
void pn_wheel(float x, float y, float dx, float dy, int mods);
/* A key: key is a printable character's code, or one of the PN_K codes; mods PN_SHIFT and the others. Returns 1 if
 * the core used it. intext is 1 while the platform's text input has it. */
#define PN_K_ENTER 0x100
#define PN_K_ESC 0x101
#define PN_K_TAB 0x102
#define PN_K_BACK 0x103
#define PN_K_LEFT 0x104
#define PN_K_RIGHT 0x105
#define PN_K_UP 0x106
#define PN_K_DOWN 0x107
#define PN_K_PGUP 0x108
#define PN_K_PGDN 0x109
#define PN_K_HOME 0x10A
#define PN_K_END 0x10B
#define PN_K_DEL 0x10C
#define PN_SHIFT 1
#define PN_CTRL 2
#define PN_ALT 4
#define PN_CMD 8
int pn_key(int key, int mods, int intext);
void pn_text(const char *value, int caret);
void pn_resize(void);
void pn_visible(int shown);
void pn_route(void);
void pn_cred_submit(const char *name, const char *secret);
void pn_cred_cancel(void);
void pn_cred_stay(int on);
void pn_push_state(int state, const char *kinds);
void pn_push_error(const char *text);
void pn_mirror(int id, int press);
void pn_fetched(int id, const char *body, int n);

#endif
