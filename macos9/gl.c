/* Mac OS 9 platform: OpenGL and AGL. Apple's OpenGL is the shared library OpenGLLibrary, which exports every gl and
 * agl call. The program asks the Code Fragment Manager for the calls it uses when it starts, so it needs neither Apple's
 * headers nor an import library, and it can say what is wrong in words when the library is not there. The core's own
 * gl calls (core/pn_gl.h) are the functions below, which pass each on to Apple's. */
#include <Multiverse.h>
#include <stdio.h>
#include <string.h>
#include "../core/pn_gl.h"
#include "mac.h"
#include "logic.h"

/* ---- AGL, as agl.h declares it ---- */
typedef void *AGLContext;
typedef void *AGLPixelFormat;
enum {
    AGL_NONE = 0, AGL_RGBA = 4, AGL_DOUBLEBUFFER = 5, AGL_RED_SIZE = 8, AGL_GREEN_SIZE = 9, AGL_BLUE_SIZE = 10, AGL_ALPHA_SIZE = 11,
    AGL_DEPTH_SIZE = 12, AGL_PIXEL_SIZE = 50, AGL_ACCELERATED = 73
};
#define GL_RENDERER_NAME 0x1F01
#define GL_UNPACK_ALIGNMENT_NAME 0x0CF5

static AGLPixelFormat (*aglChoosePixelFormat)(const GDHandle *, long, const long *);
static void (*aglDestroyPixelFormat)(AGLPixelFormat);
static AGLContext (*aglCreateContext)(AGLPixelFormat, AGLContext);
static unsigned char (*aglDestroyContext)(AGLContext);
static unsigned char (*aglSetDrawable)(AGLContext, CGrafPtr);
static unsigned char (*aglSetCurrentContext)(AGLContext);
static void (*aglSwapBuffers)(AGLContext);
static unsigned char (*aglUpdateContext)(AGLContext);
static unsigned char (*aglDescribePixelFormat)(AGLPixelFormat, long, long *);
static unsigned char (*aglGetInteger)(AGLContext, long, long *);
static unsigned long (*aglGetError)(void);
static const unsigned char *(*glGetStringP)(unsigned long);
static void (*glPixelStoreiP)(unsigned long, long);

#define GL_LIST(V, R) \
    V(glMatrixMode, (GLenum mode), (mode)) \
    V(glLoadIdentity, (void), ()) \
    V(glLoadMatrixf, (const GLfloat *m), (m)) \
    V(glMultMatrixf, (const GLfloat *m), (m)) \
    V(glPushMatrix, (void), ()) \
    V(glPopMatrix, (void), ()) \
    V(glTranslatef, (GLfloat x, GLfloat y, GLfloat z), (x, y, z)) \
    V(glScalef, (GLfloat x, GLfloat y, GLfloat z), (x, y, z)) \
    V(glRotatef, (GLfloat angle, GLfloat x, GLfloat y, GLfloat z), (angle, x, y, z)) \
    V(glOrtho, (GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f), (l, r, b, t, n, f)) \
    V(glFrustum, (GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f), (l, r, b, t, n, f)) \
    V(glViewport, (GLint x, GLint y, GLsizei w, GLsizei h), (x, y, w, h)) \
    V(glEnable, (GLenum cap), (cap)) \
    V(glDisable, (GLenum cap), (cap)) \
    V(glEnableClientState, (GLenum array), (array)) \
    V(glDisableClientState, (GLenum array), (array)) \
    V(glVertexPointer, (GLint size, GLenum type, GLsizei stride, const GLvoid *p), (size, type, stride, p)) \
    V(glNormalPointer, (GLenum type, GLsizei stride, const GLvoid *p), (type, stride, p)) \
    V(glGetIntegerv, (GLenum pname, GLint *params), (pname, params)) \
    R(GLenum, glGetError, (void), ()) \
    V(glColorPointer, (GLint size, GLenum type, GLsizei stride, const GLvoid *p), (size, type, stride, p)) \
    V(glTexCoordPointer, (GLint size, GLenum type, GLsizei stride, const GLvoid *p), (size, type, stride, p)) \
    V(glDrawArrays, (GLenum mode, GLint first, GLsizei count), (mode, first, count)) \
    V(glDrawElements, (GLenum mode, GLsizei count, GLenum type, const GLvoid *indices), (mode, count, type, indices)) \
    V(glColor4f, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a)) \
    V(glNormal3f, (GLfloat x, GLfloat y, GLfloat z), (x, y, z)) \
    V(glLightfv, (GLenum light, GLenum pname, const GLfloat *v), (light, pname, v)) \
    V(glLightModelfv, (GLenum pname, const GLfloat *v), (pname, v)) \
    V(glMaterialfv, (GLenum face, GLenum pname, const GLfloat *v), (face, pname, v)) \
    V(glMaterialf, (GLenum face, GLenum pname, GLfloat v), (face, pname, v)) \
    V(glColorMaterial, (GLenum face, GLenum mode), (face, mode)) \
    V(glGenTextures, (GLsizei n, GLuint *ids), (n, ids)) \
    V(glDeleteTextures, (GLsizei n, const GLuint *ids), (n, ids)) \
    V(glBindTexture, (GLenum target, GLuint id), (target, id)) \
    V(glTexImage2D, (GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const GLvoid *pixels), \
      (target, level, internal, w, h, border, format, type, pixels)) \
    V(glTexSubImage2D, (GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid *pixels), \
      (target, level, x, y, w, h, format, type, pixels)) \
    V(glTexParameteri, (GLenum target, GLenum pname, GLint v), (target, pname, v)) \
    V(glTexEnvi, (GLenum target, GLenum pname, GLint v), (target, pname, v)) \
    V(glBlendFunc, (GLenum s, GLenum d), (s, d)) \
    V(glDepthFunc, (GLenum f), (f)) \
    V(glDepthMask, (GLboolean on), (on)) \
    V(glCullFace, (GLenum face), (face)) \
    V(glScissor, (GLint x, GLint y, GLsizei w, GLsizei h), (x, y, w, h)) \
    V(glClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a)) \
    V(glClear, (GLbitfield mask), (mask)) \
    V(glColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a), (r, g, b, a)) \
    V(glFlush, (void), ())

/* each call is a pointer to Apple's and a function that passes the core's call to it */
#define DEFINE_V(name, params, args) static void (*p_##name) params; void name params { p_##name args; }
#define DEFINE_R(ret, name, params, args) static ret (*p_##name) params; ret name params { return p_##name args; }
GL_LIST(DEFINE_V, DEFINE_R)

static char problem[160];
static AGLContext ctx;
static AGLPixelFormat pixel_format;
static CGrafPtr drawable;
static char renderer[64];
static char format[80];
static char color[80];

const char *pm_gl_error(void) { return problem; }
const char *pm_gl_renderer(void) { return renderer; }
const char *pm_gl_format(void) { return format; }
const char *pm_gl_color(void) { return color; }

/* How the driver shows the frames: the PowerBook Air plug-in's own answer to aglGetInteger 'PBAp' (logic.h) */
static int present = PM_PRESENT_UNKNOWN;
int pm_gl_present(void) { return present; }
static void ask_present(void) {
    long v[4] = {-1, -1, -1, -1};
    int ok = ctx && aglGetInteger(ctx, PM_AGL_PRESENT, v);
    present = pm_present_mode(ok, v[0]);
    pm_trace("present", pm_present_name(present));
}

static void fail(const char *text) {
    size_t n = strlen(text);
    if (n > sizeof problem - 1) n = sizeof problem - 1;
    memcpy(problem, text, n);
    problem[n] = 0;
}

static int bind(ConnectionID lib, const char *name, void *slot) {
    Str255 p;
    Ptr where = 0;
    SymClass cls;
    size_t n = strlen(name);
    p[0] = (unsigned char)n;
    memcpy(p + 1, name, n);
    if (FindSymbol(lib, p, &where, &cls) || !where) return 0;
    *(void **)slot = where;
    return 1;
}

int pm_gl_load(void) {
    ConnectionID lib;
    Ptr main;
    Str255 err;
    OSErr e = GetSharedLibrary("\pOpenGLLibrary", kPowerPCArch, kReferenceCFrag, &lib, &main, err);
    char text[160];
    if (e) {
        fail("Apple's OpenGL is not installed on this Mac.");
        return 0;
    }
#define BIND_V(name, params, args) if (!bind(lib, #name, &p_##name)) { strcpy(text, "OpenGL does not have " #name "."); fail(text); return 0; }
#define BIND_R(ret, name, params, args) BIND_V(name, params, args)
    GL_LIST(BIND_V, BIND_R)
    if (!bind(lib, "aglChoosePixelFormat", &aglChoosePixelFormat) || !bind(lib, "aglDestroyPixelFormat", &aglDestroyPixelFormat) ||
        !bind(lib, "aglCreateContext", &aglCreateContext) || !bind(lib, "aglDestroyContext", &aglDestroyContext) ||
        !bind(lib, "aglSetDrawable", &aglSetDrawable) || !bind(lib, "aglSetCurrentContext", &aglSetCurrentContext) ||
        !bind(lib, "aglSwapBuffers", &aglSwapBuffers) || !bind(lib, "aglUpdateContext", &aglUpdateContext) ||
        !bind(lib, "aglGetError", &aglGetError) || !bind(lib, "aglDescribePixelFormat", &aglDescribePixelFormat) || !bind(lib, "glGetString", &glGetStringP) ||
        !bind(lib, "glPixelStorei", &glPixelStoreiP) || !bind(lib, "aglGetInteger", &aglGetInteger)) {
        fail("OpenGL does not have the calls for a window.");
        return 0;
    }
    return 1;
}

/* A double-buffered RGBA pixel format with at least five bits of each color, so that no driver hands back an indexed or
 * 8-bit format, and a depth buffer, as deep as the card has, else one without. It asks for an accelerated renderer first,
 * which is the card's, and when there is none it asks again for any renderer, which is Apple's software renderer. */
static AGLPixelFormat choose(GDHandle dev) {
    static const long depths[] = {24, 16, 0};
    int i, accel;
    for (accel = 1; accel >= 0; accel--) {
        for (i = 0; i < 3; i++) {
            long attribs[16];
            int n = 0;
            AGLPixelFormat pf;
            attribs[n++] = AGL_RGBA;
            attribs[n++] = AGL_DOUBLEBUFFER;
            attribs[n++] = AGL_RED_SIZE; attribs[n++] = 5;
            attribs[n++] = AGL_GREEN_SIZE; attribs[n++] = 5;
            attribs[n++] = AGL_BLUE_SIZE; attribs[n++] = 5;
            if (accel) attribs[n++] = AGL_ACCELERATED;
            if (depths[i]) { attribs[n++] = AGL_DEPTH_SIZE; attribs[n++] = depths[i]; }
            attribs[n++] = AGL_NONE;
            pf = aglChoosePixelFormat(&dev, 1, attribs);
            if (pf) return pf;
        }
    }
    return 0;
}

int pm_gl_open(void *window) {
    const unsigned char *r;
    GDHandle dev = GetMainDevice();
    drawable = (CGrafPtr)window;
    pixel_format = choose(dev);
    if (!pixel_format) { fail("OpenGL has no pixel format with thousands of colors for this screen."); return 0; }
    {
        /* the color bits the format really has: a format with fewer than five bits of a color is not used. A driver that
         * answers 0 for all of them has not said, and is believed. */
        long px = 0, red = 0, green = 0, blue = 0, alpha = 0;
        aglDescribePixelFormat(pixel_format, AGL_PIXEL_SIZE, &px);
        aglDescribePixelFormat(pixel_format, AGL_RED_SIZE, &red);
        aglDescribePixelFormat(pixel_format, AGL_GREEN_SIZE, &green);
        aglDescribePixelFormat(pixel_format, AGL_BLUE_SIZE, &blue);
        aglDescribePixelFormat(pixel_format, AGL_ALPHA_SIZE, &alpha);
        snprintf(color, sizeof color, "%ld-bit color (red %ld, green %ld, blue %ld, alpha %ld)", px, red, green, blue, alpha);
        pm_trace("screen", color);
        if ((px > 0 && px < 15) || ((red || green || blue) && !pm_format_ok(red, green, blue))) {
            fail("OpenGL gave a pixel format with fewer than thousands of colors.");
            return 0;
        }
    }
    ctx = aglCreateContext(pixel_format, 0);
    if (!ctx) { fail("OpenGL could not make a context."); return 0; }
    if (!aglSetDrawable(ctx, drawable)) { fail("OpenGL could not draw into the window."); return 0; }
    if (!aglSetCurrentContext(ctx)) { fail("OpenGL could not use its context."); return 0; }
    glPixelStoreiP(GL_UNPACK_ALIGNMENT_NAME, 1);        /* the core's coverage textures have no padding at the end of a row, as on the web */
    ask_present();
    {
        /* what the driver really gave, whatever the program asked for first */
        long dbl = 0, accel = 0, depth = 0;
        aglDescribePixelFormat(pixel_format, AGL_DOUBLEBUFFER, &dbl);
        aglDescribePixelFormat(pixel_format, AGL_ACCELERATED, &accel);
        aglDescribePixelFormat(pixel_format, AGL_DEPTH_SIZE, &depth);
        strcpy(format, dbl ? "double buffered" : "single buffered");
        strcat(format, accel ? ", accelerated" : ", not accelerated");
        if (depth) {
            char d[24];
            d[0] = 0;
            strcat(d, ", ");
            if (depth >= 10) { d[2] = (char)('0' + depth / 10); d[3] = (char)('0' + depth % 10); d[4] = 0; } else { d[2] = (char)('0' + depth); d[3] = 0; }
            strcat(d, "-bit depth buffer");
            strcat(format, d);
        } else strcat(format, ", no depth buffer");
    }
    r = glGetStringP(GL_RENDERER_NAME);
    renderer[0] = 0;
    if (r) { strncpy(renderer, (const char *)r, sizeof renderer - 1); renderer[sizeof renderer - 1] = 0; }
    return 1;
}

void pm_gl_close(void) {
    if (ctx) {
        aglSetCurrentContext(0);
        aglSetDrawable(ctx, 0);
        aglDestroyContext(ctx);
        ctx = 0;
    }
    if (pixel_format) { aglDestroyPixelFormat(pixel_format); pixel_format = 0; }
}

/* The context draws into another window from now on. 1 when it could. */
int pm_gl_attach(void *window) {
    if (!ctx) return 0;
    pm_trace("call", "aglSetDrawable");
    if (!aglSetDrawable(ctx, (CGrafPtr)window)) return 0;
    drawable = (CGrafPtr)window;
    pm_trace("call", "aglUpdateContext");
    aglUpdateContext(ctx);
    ask_present();
    return 1;
}

void pm_gl_swap(void) { if (ctx) { pm_trace_repeat("swap", "aglSwapBuffers"); aglSwapBuffers(ctx); } }
void pm_gl_resized(void) { if (ctx) { pm_trace("call", "aglUpdateContext"); aglUpdateContext(ctx); } }
