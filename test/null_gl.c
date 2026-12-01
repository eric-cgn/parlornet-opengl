/* A GL for the native tests: every operation of client/core/pn_gl.h, recording what it is given and checking the
 * drawing contract, OpenGL 1.1 (textures RGBA with power-of-two sides up to 1024, the allowed modes, matrix stacks
 * that balance). */
#include <stdio.h>
#include <string.h>
#include "../core/pn_gl.h"
#include "null_gl.h"

int gl_calls, gl_draws, gl_textures, gl_errors, gl_depth[3];
int gl_max_texture = 1024;     /* what GL_MAX_TEXTURE_SIZE answers */
int gl_oom_above;              /* a texture with more texels than this (when not 0) is refused for lack of memory */
int gl_oom_count;              /* how many were refused */
gl_upload gl_up[GL_UP_MAX];    /* the uploads that carried pixels, the first GL_UP_MAX since gl_up_clear() */
int gl_nup, gl_up_total, gl_misaligned;
static GLenum gl_error;
static GLuint next = 1;
static int mode;

void gl_up_clear(void) { gl_nup = 0; gl_up_total = 0; gl_misaligned = 0; }
/* an upload that carries pixels: its place in the log, and its rows must be whole 4-byte units, which is what a card at GL's default
 * alignment of 4 reads right (the platforms set the alignment to 1, and the core does not rely on it) */
static void up(int sub, GLint in, GLsizei w, GLsizei h, GLenum f, const GLvoid *p) {
    int bpp = f == GL_RGBA ? 4 : 1;
    if (!p) return;
    if ((w * bpp) % 4) gl_misaligned++;
    gl_up_total++;
    if (gl_nup < GL_UP_MAX) {
        gl_up[gl_nup].sub = sub; gl_up[gl_nup].w = w; gl_up[gl_nup].h = h; gl_up[gl_nup].bpp = bpp;
        gl_up[gl_nup].bits = in == GL_RGBA ? 32 : in == GL_RGBA4 ? 16 : in == GL_ALPHA4 ? 4 : 8;
        gl_nup++;
    }
}
static void err(const char *what) { gl_errors++; printf("GL contract: %s\n", what); }
static int pow2(int n) { return n > 0 && n <= gl_max_texture && !(n & (n - 1)); }
static int slot(GLenum m) { return m == GL_PROJECTION ? 1 : m == GL_TEXTURE ? 2 : 0; }

void glMatrixMode(GLenum m) { gl_calls++; if (m != GL_MODELVIEW && m != GL_PROJECTION && m != GL_TEXTURE) err("matrix mode"); mode = slot(m); }
void glLoadIdentity(void) { gl_calls++; }
void glLoadMatrixf(const GLfloat *m) { gl_calls++; (void)m; }
void glMultMatrixf(const GLfloat *m) { gl_calls++; (void)m; }
void glPushMatrix(void) { gl_calls++; if (++gl_depth[mode] > 32) err("matrix stack overflow"); }
void glPopMatrix(void) { gl_calls++; if (--gl_depth[mode] < 0) err("matrix stack underflow"); }
void glTranslatef(GLfloat x, GLfloat y, GLfloat z) { gl_calls++; (void)x; (void)y; (void)z; }
void glScalef(GLfloat x, GLfloat y, GLfloat z) { gl_calls++; (void)x; (void)y; (void)z; }
void glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z) { gl_calls++; (void)a; (void)x; (void)y; (void)z; }
void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) { gl_calls++; (void)l; (void)r; (void)b; (void)t; (void)n; (void)f; }
void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) { gl_calls++; (void)l; (void)r; (void)b; (void)t; (void)n; (void)f; }
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { gl_calls++; (void)x; (void)y; if (w <= 0 || h <= 0) err("viewport"); }
void glEnable(GLenum c) { gl_calls++; (void)c; }
void glDisable(GLenum c) { gl_calls++; (void)c; }
void glEnableClientState(GLenum a) { gl_calls++; (void)a; }
void glDisableClientState(GLenum a) { gl_calls++; (void)a; }
void glVertexPointer(GLint s, GLenum t, GLsizei st, const GLvoid *p) { gl_calls++; if (t != GL_FLOAT || !p) err("vertex pointer"); (void)s; (void)st; }
void glNormalPointer(GLenum t, GLsizei st, const GLvoid *p) { gl_calls++; if (t != GL_FLOAT || !p) err("normal pointer"); (void)st; }
void glColorPointer(GLint s, GLenum t, GLsizei st, const GLvoid *p) { gl_calls++; (void)s; (void)t; (void)st; (void)p; }
void glTexCoordPointer(GLint s, GLenum t, GLsizei st, const GLvoid *p) { gl_calls++; if (t != GL_FLOAT || !p) err("texcoord pointer"); (void)s; (void)st; }
void glDrawArrays(GLenum m, GLint f, GLsizei n) { gl_calls++; gl_draws++; (void)m; (void)f; if (n < 0) err("draw count"); }
void glDrawElements(GLenum m, GLsizei n, GLenum t, const GLvoid *i) { gl_calls++; gl_draws++; (void)m; if (t != GL_UNSIGNED_SHORT || !i || n < 0) err("draw elements"); }
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { gl_calls++; (void)r; (void)g; (void)b; (void)a; }
void glNormal3f(GLfloat x, GLfloat y, GLfloat z) { gl_calls++; (void)x; (void)y; (void)z; }
void glLightfv(GLenum l, GLenum p, const GLfloat *v) { gl_calls++; if (l != GL_LIGHT0 && l != GL_LIGHT1) err("only two lights"); (void)p; (void)v; }
void glLightModelfv(GLenum p, const GLfloat *v) { gl_calls++; (void)p; (void)v; }
void glMaterialfv(GLenum f, GLenum p, const GLfloat *v) { gl_calls++; (void)f; (void)p; (void)v; }
void glMaterialf(GLenum f, GLenum p, GLfloat v) { gl_calls++; (void)f; (void)p; (void)v; }
void glColorMaterial(GLenum f, GLenum m) { gl_calls++; (void)f; (void)m; }
void glGenTextures(GLsizei n, GLuint *ids) { int i; gl_calls++; for (i = 0; i < n; i++) ids[i] = next++; gl_textures += n; }
void glDeleteTextures(GLsizei n, const GLuint *ids) { gl_calls++; gl_textures -= n; (void)ids; }
void glBindTexture(GLenum t, GLuint id) { gl_calls++; (void)t; (void)id; }
void glTexImage2D(GLenum t, GLint l, GLint in, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const GLvoid *p) {
    gl_calls++; (void)t;
    up(0, in, w, h, f, p);
    if (!pow2(w) || !pow2(h)) { char m[64]; sprintf(m, "texture %d by %d", w, h); err(m); }
    if (l || b || ty != GL_UNSIGNED_BYTE || !(((in == GL_RGBA || in == GL_RGBA4) && f == GL_RGBA) || ((in == GL_ALPHA || in == GL_ALPHA4) && f == GL_ALPHA))) err("texture format");
    if (gl_oom_above && (long)w * h > gl_oom_above) { gl_error = GL_OUT_OF_MEMORY; gl_oom_count++; }
}
void glGetIntegerv(GLenum pname, GLint *params) { gl_calls++; if (pname == GL_MAX_TEXTURE_SIZE) *params = gl_max_texture; }
GLenum glGetError(void) { GLenum e = gl_error; gl_error = 0; return e; }
void glTexSubImage2D(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const GLvoid *p) {
    gl_calls++; (void)t; (void)l; (void)x; (void)y; (void)ty;
    up(1, f == GL_RGBA ? GL_RGBA4 : GL_ALPHA4, w, h, f, p);       /* the bits of a part of a texture are the texture's; this log only needs the size */
}
void glTexParameteri(GLenum t, GLenum p, GLint v) { gl_calls++; (void)t; (void)p; if (v != GL_LINEAR && v != GL_CLAMP) err("texture parameter"); }
void glTexEnvi(GLenum t, GLenum p, GLint v) { gl_calls++; (void)t; (void)p; if (v != GL_MODULATE && v != GL_DECAL) err("texture mode"); }
void glBlendFunc(GLenum s, GLenum d) { gl_calls++; if (s != GL_SRC_ALPHA || d != GL_ONE_MINUS_SRC_ALPHA) err("blend"); }
void glDepthFunc(GLenum f) { gl_calls++; (void)f; }
void glDepthMask(GLboolean on) { gl_calls++; (void)on; }
void glCullFace(GLenum f) { gl_calls++; (void)f; }
void glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { gl_calls++; (void)x; (void)y; (void)w; (void)h; }
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { gl_calls++; (void)r; (void)g; (void)b; (void)a; }
void glClear(GLbitfield m) { gl_calls++; (void)m; }
void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { gl_calls++; (void)r; (void)g; (void)b; (void)a; }
void glFlush(void) { gl_calls++; }
