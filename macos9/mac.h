/* Mac OS 9 platform: what its files share. */
#ifndef PM_MAC_H
#define PM_MAC_H

#include "logic.h"

/* gl.c: OpenGL and AGL, looked up in the system's OpenGLLibrary when the program starts. */
int pm_gl_load(void);                       /* 1 when the library is there and has every call the core uses */
int pm_gl_open(void *window);               /* makes a context that draws into the window, and makes it current; 1 on success */
void pm_gl_close(void);
void pm_gl_swap(void);
int pm_gl_attach(void *window);              /* draw into another window; 1 on success */
void pm_gl_resized(void);                   /* the window moved or changed size */
const char *pm_gl_renderer(void);           /* the renderer's name, or "" */
const char *pm_gl_format(void);             /* the pixel format it gave, in words, such as "double buffered, accelerated, 24-bit depth buffer" */
const char *pm_gl_color(void);
int pm_gl_present(void);                    /* PM_PRESENT_WINDOW, PM_PRESENT_DIRECT or PM_PRESENT_UNKNOWN: how the driver shows the frames */              /* its color bits in words, such as "16-bit color (red 5, green 5, blue 5, alpha 0)" */
const char *pm_gl_error(void);              /* why pm_gl_load or pm_gl_open failed, in words */

/* net.c: Open Transport. */
extern const pm_transport pm_ot;
int pm_ot_start(void);                      /* 1 when Open Transport is there */
void pm_ot_stop(void);

/* prefs.c: the preferences file. */
void pm_prefs_load(void);
void pm_prefs_save(void);

/* sound.c */
void pm_sound_start(void);
void pm_sound_stop(void);

/* cursor.c: the system's pointer is hidden over the window, where the program draws its own */
void pm_cursor_hide(void);
void pm_cursor_show(void);                  /* every way out of the window, every dialog and the end of the program call this */
int pm_cursor_hidden(void);
void pm_cursor_system(int shape);           /* the system's pointer gets a PF_CUR_ shape (cursor.c) */
void pm_cursor_forget(void);                /* the shape it has is not known any more */
void pm_cursor_draw(int shape, int x, int y, int w, int h);   /* a PF_CUR_ shape, its hot spot at x, y, over the frame just drawn */

/* platform.c: whether a text field has the keyboard, and whether it holds a password */
int pm_typing(void);
int pm_typing_secret(void);

/* main.c: a call or an event for the ring of what the program did (evlog.c); pm_trace_repeat makes one line of many in a row */
void pm_trace(const char *kind, const char *text);
void pm_trace_repeat(const char *kind, const char *text);

/* main.c */
void *pm_window(void);
void pm_set_title(const char *text);

#endif
